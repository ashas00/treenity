// A topic and its own thread (subject VI.7), and the registry of all topics. Who owns what is
// ADR 0006: the main thread pushes commands, the topic's thread pops them and is the only one that
// touches the topic's log, its prefix index and its consumers' FIFOs.
export module topic;

import std;
import delivery_messages;
import fifo;
import message_codec;
import prefix_index;
import protocol_constants;
import protocol_types;
import topic_log;

// Not exported, so only this module sees them, but not in an anonymous namespace either: Topic
// is exported and holds them, and an exported class must not expose a type local to one file.
struct AppendCommand {
    std::vector<std::byte> key;
    std::vector<std::byte> value;
};

struct AttachCommand {
    std::string name;
    Fifo fifo;
    std::vector<std::byte> prefix;
    std::uint32_t start_offset;
};

struct DetachCommand {
    std::string name;
};

struct StopCommand {};

using TopicCommand = std::variant<AppendCommand, AttachCommand, DetachCommand, StopCommand>;

// A consumer attached to the topic right now.
struct Consumer {
    Fifo fifo;
    std::vector<std::byte> prefix;
    // Messages before it were not asked for: --offset may point past the end of the log.
    std::uint32_t start_offset;
};

export class Topic {
public:
    // Starts the topic's thread.
    explicit Topic(std::string name) : log_{std::move(name)}, thread_{[this] { run(); }} {}

    // A destroyed topic stops its thread first, so the thread never uses a destroyed member.
    ~Topic() { stop(); }

    // The thread holds `this`: a copied or moved Topic would leave it pointing at the old one.
    Topic(const Topic&) = delete;
    Topic& operator=(const Topic&) = delete;

    // Set before the thread starts and never changed, so any thread may read it.
    [[nodiscard]] const std::string& name() const { return log_.name(); }

    // Queues a message; the topic's thread gives it the next offset and delivers it to every
    // consumer whose prefix starts its key. Returns at once.
    void append(std::vector<std::byte> key, std::vector<std::byte> value) {
        push(AppendCommand{std::move(key), std::move(value)});
    }

    // Hands a consumer to the topic's thread, at READY. The thread first sends every matching
    // message from start_offset to the end of the log, then every matching new one: in offset
    // order, none twice, because the same thread appends. A consumer with the same name is
    // replaced. fifo is the consumer FIFO, opened O_WRONLY | O_NONBLOCK: writes to it have a
    // deadline (kDeliverTimeout), which works only on a non-blocking end.
    void attach(std::string name, Fifo fifo, std::vector<std::byte> prefix,
                std::uint32_t start_offset) {
        push(AttachCommand{std::move(name), std::move(fifo), std::move(prefix), start_offset});
    }

    // At DISCONNECT: the thread closes the consumer's FIFO and sends it nothing more.
    void detach(std::string name) { push(DetachCommand{std::move(name)}); }

    // Lets the thread finish the commands queued before, send SHUTDOWN to its consumers and close
    // their FIFOs, then waits for it to return. Commands queued after stop() are never run.
    // A second call does nothing.
    void stop() {
        if (thread_.joinable()) {
            push(StopCommand{});
            thread_.join();
        }
    }

    // The consumers the thread dropped since the last call, because a write to them failed or
    // timed out. Not those that left by detach or were replaced by attach: the main thread
    // asked for those itself.
    [[nodiscard]] std::vector<std::string> take_dropped() {
        const std::scoped_lock lock{dropped_mutex_};
        return std::exchange(dropped_, {});
    }

    // Belongs to the topic's thread: read it only after stop(), when that thread has returned.
    [[nodiscard]] const TopicLog& log() const { return log_; }

private:
    void push(TopicCommand command) {
        {
            const std::scoped_lock lock{queue_mutex_};
            commands_.push_back(std::move(command));
        }
        // After the unlock: the woken thread can take the mutex at once.
        queue_ready_.notify_one();
    }

    TopicCommand pop() {
        std::unique_lock lock{queue_mutex_};
        // The predicate guards against spurious wakeups and against a push made before the wait.
        queue_ready_.wait(lock, [this] { return !commands_.empty(); });
        TopicCommand command = std::move(commands_.front());
        commands_.pop_front();
        return command;
    }

    // The topic's thread. It holds no lock while it works on a command, so the main thread is never
    // kept waiting on a push for longer than a push_back.
    void run() {
        while (true) {
            TopicCommand command = pop();
            if (std::holds_alternative<StopCommand>(command)) {
                shut_down();
                return;
            }
            if (auto* append = std::get_if<AppendCommand>(&command)) {
                on_append(std::move(*append));
            } else if (auto* attach = std::get_if<AttachCommand>(&command)) {
                on_attach(std::move(*attach));
            } else if (const auto* detach = std::get_if<DetachCommand>(&command)) {
                remove(detach->name);
            }
        }
    }

    void on_append(AppendCommand append) {
        // The log keeps its own copy; this one is matched against the prefixes and sent.
        const Message message{log_.append(append.key, append.value), std::move(append.key),
                              std::move(append.value)};
        const auto frame = encode_deliver(message);
        for (const std::string& subscriber : index_.match(message.key)) {
            // Every name in the index is in consumers_: both change together.
            if (message.offset >= consumers_.find(subscriber)->second.start_offset) {
                (void)deliver(subscriber, frame);
            }
        }
    }

    void on_attach(AttachCommand attach) {
        remove(attach.name);
        Consumer consumer{std::move(attach.fifo), attach.prefix, attach.start_offset};
        consumers_.emplace(attach.name, std::move(consumer));
        // Nothing is appended while it catches up: only this thread appends.
        for (std::uint32_t offset = attach.start_offset; offset < log_.size(); ++offset) {
            const Message* message = log_.read(offset);
            if (std::ranges::starts_with(message->key, attach.prefix) &&
                !deliver(attach.name, encode_deliver(*message))) {
                return; // dropped: not added to the index
            }
        }
        index_.add(attach.prefix, std::move(attach.name));
    }

    // Every message fits in a frame: PRODUCE refuses records over kMaxRecordSize.
    static std::vector<std::byte> encode_deliver(const Message& message) {
        return *encode(Delivery{DeliverMessage{message.offset, message.key, message.value}});
    }

    // Writes one frame to the consumer; when the write fails or times out, drops the consumer and
    // reports it to the main thread. Returns whether the consumer is still attached.
    bool deliver(const std::string& subscriber, std::span<const std::byte> frame) {
        const auto written = consumers_.at(subscriber).fifo.write_frame(frame, kDeliverTimeout);
        if (written) {
            return true;
        }
        std::println(std::cerr, "server: topic '{}': dropped consumer '{}': {}", name(),
                     subscriber, written.error().message());
        remove(subscriber);
        const std::scoped_lock lock{dropped_mutex_};
        dropped_.push_back(subscriber);
        return false;
    }

    // Forgets the consumer and closes its FIFO, if it is attached.
    void remove(const std::string& subscriber) {
        const auto consumer = consumers_.find(subscriber);
        if (consumer == consumers_.end()) {
            return;
        }
        // Not in the index if it was dropped while catching up: then index_.remove() finds nothing.
        (void)index_.remove(consumer->second.prefix, subscriber);
        consumers_.erase(consumer);
    }

    // SHUTDOWN to every consumer, with the same deadline as a delivery (ADR 0006, "Shutdown").
    // Their FIFOs close when consumers_ is cleared.
    void shut_down() {
        const auto frame = *encode(Delivery{ShutdownMessage{}});
        for (auto& [subscriber, consumer] : consumers_) {
            if (const auto written = consumer.fifo.write_frame(frame, kDeliverTimeout); !written) {
                std::println(std::cerr, "server: topic '{}': no SHUTDOWN for consumer '{}': {}",
                             name(), subscriber, written.error().message());
            }
        }
        consumers_.clear();
    }

    TopicLog log_;
    // Only the topic's thread uses these two.
    PrefixIndex index_;
    std::map<std::string, Consumer, std::less<>> consumers_;

    std::mutex queue_mutex_;
    std::condition_variable queue_ready_;
    std::deque<TopicCommand> commands_;

    std::mutex dropped_mutex_;
    std::vector<std::string> dropped_;

    // Declared last, so it starts after every member it uses is built, and is joined (by the
    // destructor's stop()) before any of them is destroyed.
    std::thread thread_;
};

// All topics of the server, in creation order (LIST prints them in that order).
// Not thread-safe: only the main thread uses it (ADR 0006).
// Names are not checked here: the request handler answers BAD_REQUEST for an invalid one.
export class TopicRegistry {
public:
    // Fails with TopicExists, which the handler sends back as ERR TOPIC_EXISTS.
    [[nodiscard]] std::expected<Topic*, ErrorType> create(std::string_view name) {
        if (find(name) != nullptr) {
            return std::unexpected{ErrorType::TopicExists};
        }
        topics_.push_back(std::make_unique<Topic>(std::string{name}));
        return topics_.back().get();
    }

    // nullptr if there is no such topic. A linear search: topics are few, and the subject grades
    // other structures (the client hashmap and the prefix index, M2).
    [[nodiscard]] Topic* find(std::string_view name) const {
        for (const auto& topic : topics_) {
            if (topic->name() == name) {
                return topic.get();
            }
        }
        return nullptr;
    }

    [[nodiscard]] std::vector<std::string> names() const {
        std::vector<std::string> result;
        result.reserve(topics_.size());
        for (const auto& topic : topics_) {
            result.push_back(topic->name());
        }
        return result;
    }

private:
    // unique_ptr, not Topic itself: a Topic cannot move (its thread holds `this`), and the
    // pointers that create() and find() return must stay valid when the vector grows.
    std::vector<std::unique_ptr<Topic>> topics_;
};
