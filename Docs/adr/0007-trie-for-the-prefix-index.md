# 0007: A trie for the prefix index

- Status: proposed
- Date: 2026-12-15
- Deciders: Anton, Sasha

## Context

For every message, a topic must find the consumers whose `--prefix` starts the message key
(subject VI.9). The lookup runs once per message, so its cost should not grow with the number of
consumers. Consumers with an empty prefix get every message and must be added "without data
structure traversal". Keys and prefixes are bytes, since `--raw` keys may hold any byte. The
subject lets us choose the structure but asks us to justify it, here and in the README.

## Options

1. **A list of all consumers**, each checked against the key: simplest, but every message costs
   one comparison per consumer.
2. **A hash table from prefix to consumers**, probing every prefix of the key: `key.size()`
   lookups, but each one hashes a prefix of the key again, and the table holds no structure to explain.
3. **A trie**: one node per byte of a prefix. Walking the key from the root meets exactly the
   prefixes that start it, in order, so a lookup visits at most `key.size()` nodes.
4. **A sorted container (red-black or AVL tree) of prefixes**: needs one search per prefix
   length, like the hash table, and gains nothing over the trie for this query.

## Decision

A trie (`src/server/prefix_index.cppm`), storing subscriber names, with:

- **Empty-prefix subscribers in their own list**, copied into the result before the walk (VI.9).
- **Children in a `std::map<std::byte, std::unique_ptr<Node>>`**: a node keeps only the bytes that
  follow it in some prefix. An array of 256 pointers would be faster to index, but costs 2 KiB per
  node, and most nodes of real prefixes such as `user.create` have one child. The trie itself is
  ours; the map is the library container the subject tolerates, justified here.
- **`remove` deletes the nodes it leaves without subscribers or children**, so the trie holds only
  the prefixes in use, and consumers that come and go do not leak nodes.
- **Names, not consumer objects**: the server looks a name up in the client hashmap (#42), so the
  index does not depend on it.

## Consequences

- `match` costs `O(key.size() * log 256)` node steps plus the size of the result, whatever the
  number of consumers; `add` and `remove` cost the same in the length of the prefix.
- The result lists empty-prefix subscribers first, then the others from the shortest prefix to
  the longest. Delivery order between consumers does not matter to the subject.
- Not thread-safe: the topic thread that delivers messages owns the index (ADR 0006).
- Tested in `tests/prefix_index_test.cpp`: every case of subject VI.11, binary keys, removals
  that must keep or free nodes, and 10 000 prefixes.
