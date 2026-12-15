// A topic and its own thread (subject VI.7), and the registry of all topics. Who owns what is
// ADR 0006: the main thread pushes commands, the topic's thread pops them and is the only one that
// touches the topic's log.
export module topic;

import std;
import protocol_types;
import topic_log;

// Not exported, so only this module sees them, but not in an anonymous namespace either: Topic
// is exported and holds them, and an exported class must not expose a type local to one file.
struct AppendCommand {
    std::vector<std::byte> key;
    std::vector<std::byte> value;
};

struct StopCommand {};

using TopicCommand = std::variant<AppendCommand, StopCommand>;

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

    // Queues a message; the topic's thread gives it the next offset. Returns at once.
    void append(std::vector<std::byte> key, std::vector<std::byte> value) {
        push(AppendCommand{std::move(key), std::move(value)});
    }

    // Lets the thread finish the commands queued before, then waits for it to return. Commands
    // queued after stop() are never run. A second call does nothing.
    void stop() {
        if (thread_.joinable()) {
            push(StopCommand{});
            thread_.join();
        }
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
                return;
            }
            auto& [key, value] = std::get<AppendCommand>(command);
            log_.append(std::move(key), std::move(value));
        }
    }

    TopicLog log_;
    std::mutex queue_mutex_;
    std::condition_variable queue_ready_;
    std::deque<TopicCommand> commands_;
    // Declared last, so it starts after every member it uses is built.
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
