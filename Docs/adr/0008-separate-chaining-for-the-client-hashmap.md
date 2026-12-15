# 0008: Separate chaining for the client hashmap

- Status: proposed
- Date: 2026-12-15
- Deciders: Anton, Sasha

## Context

The server keeps the metadata of every client (topic, offset, prefix, IPC path) indexed by the
client's name (subject VI.5). The subject makes this part a graded exercise: the index must be a
hashmap we write ourselves, with explicit collision resolution (chaining or open addressing);
`std::unordered_map` and other standard hash maps are not allowed here (VI.5, VI.9). The README
has to describe the implementation.

Clients subscribe and disconnect while the server runs, so erasing is as common as inserting.
Names are 1 to 32 characters of `[a-zA-Z0-9_.-]`.

## Options

1. **Separate chaining**: each bucket holds the list of entries whose hash lands there. Erase
   simply removes the entry from its bucket. Costs one allocation per non-empty bucket.
2. **Open addressing (linear probing)**: entries live in the table itself, and a collision moves
   on to the next free slot. Cache-friendly, but an erased slot cannot just be emptied, or a
   later lookup would stop there and miss the keys past it: it needs a tombstone, and tombstones
   need their own cleanup. More logic to get right and to explain, for a table of a few clients.

## Decision

Separate chaining (`src/server/hash_map.cppm`):

- **Buckets are `std::vector<Entry>`**, not linked lists: chains hold less than one entry on
  average, and a vector keeps them in one block. Erase swaps the entry with the last one of its
  bucket and pops it, since the order inside a bucket does not matter.
- **FNV-1a, 64 bits**, as the hash: a few lines, no table, and names that differ in one
  character land in different buckets. The hash is a template parameter, so the tests can send
  every key to one bucket and check the collision path.
- **Load factor 3/4**: the table starts with 8 buckets and doubles before `size / buckets`
  passes 3/4, moving every entry to its new bucket (rehash). Lookups stay O(1) on average.
- **Keys are `std::string`**, values a template parameter; the client metadata struct is added
  by the subscribe handlers (M4).

## Consequences

- Insert, find and erase are O(1) on average and O(n) if every key collides, which the hash
  makes unlikely for real names.
- A pointer from `find` is valid only until the next insert or erase, which may move entries.
  Callers copy what they need or look the key up again.
- Not thread-safe: which threads use the client index is for ADR 0006.
- Tested in `tests/hash_map_test.cpp`: insert, find, overwrite, erase, an empty map, keys that
  all collide, 1000 keys through several rehashes, and FNV-1a reference values.
