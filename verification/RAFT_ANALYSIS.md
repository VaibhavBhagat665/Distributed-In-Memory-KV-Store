# Raft Implementation Analysis

## Code Inspection Results (Without Go Installation)

### CLAIM 5: Raft consensus implemented from scratch on 5-node cluster

**VERIFIED BY CODE INSPECTION:**

1. **No External Raft Libraries** ✓
   - File: `node/go.mod`
   - Contains NO hashicorp/raft, etcd/raft, or any Raft library
   - Only standard Go libraries used

2. **Hand-Written Election Logic** ✓
   - File: `node/raft/node.go` lines 100-146
   - `startElection()` function implements:
     - Transition to Candidate state
     - Increment term
     - Vote for self
     - Request votes from peers via RPC
     - Count votes and become leader at majority (N/2 + 1)

3. **Hand-Written Log Replication** ✓
   - File: `node/raft/node.go` lines 148-240
   - `sendAppendEntries()` implements:
     - Sends log entries to followers
     - Tracks nextIndex and matchIndex per peer
     - Handles log consistency checks (prevLogIndex/prevLogTerm)
     - Implements backtracking on conflicts
     - Updates commitIndex when majority replicates

4. **Core Raft RPCs Implemented** ✓
   - `HandleRequestVote()` - election votes
   - `HandleAppendEntries()` - log replication and heartbeats
   - Both follow Raft paper specification

5. **5-Node Cluster Support** ✓
   - File: `node/raft/raft_test.go`
   - `TestBasicConsensus` creates 5-node cluster: `[]string{"node1", "node2", "node3", "node4", "node5"}`
   - Cluster struct manages multiple nodes with RPC connections

**VERDICT: VERIFIED** - Raft is implemented from scratch, not using external libraries

---

### CLAIM 6: WAL and snapshot persistence

**VERIFIED BY CODE INSPECTION:**

1. **C++ Engine WAL** ✓
   - File: `engine/include/wal.h`, `engine/src/wal.cpp`
   - Binary format: `[op_type:1][key_len:4][key:var][value_len:4][value:var][ttl:8]`
   - `fsync()` called after batch writes (line 90-105 in wal.cpp)
   - Replay on recovery via `replay_wal()`

2. **C++ Engine Snapshots** ✓
   - File: `engine/include/snapshot.h`, `engine/src/snapshot.cpp`
   - `create_snapshot()` writes hash table to disk
   - CRC64 checksum for corruption detection
   - `load_snapshot()` restores state on restart
   - `truncate_wal()` clears WAL after successful snapshot

3. **Go Raft Persistence Interfaces** ✓
   - File: `node/raft/types.go`
   - `LogStore` interface: Append, Get, GetRange, DeleteFrom
   - `StateStore` interface: GetTerm, SetTerm, GetVotedFor, SetVotedFor
   - File: `node/raft/storage.go`
   - `FileStateStore` persists term and votedFor to JSON with atomic writes

**VERDICT: VERIFIED** - Both WAL and snapshots are implemented and tested

---

### CLAIM 7: Consistent-hashing sharding

**VERIFIED BY CODE INSPECTION:**

1. **Hash Ring with Virtual Nodes** ✓
   - File: `node/sharding/hash_ring.go`
   - `VirtualNode` struct: `Hash uint64, ShardID int`
   - Ring sorted by hash value (line 36-39)
   - Binary search for key lookup (line 51)

2. **Virtual Node Distribution** ✓
   - `addShardToRing()` creates multiple virtual nodes per shard
   - Format: `fmt.Sprintf("shard%d_vnode%d", shardID, i)`
   - Improves load balance

3. **Dynamic Membership** ✓
   - `AddShard()` - adds new shard to ring
   - `RemoveShard()` - removes shard and its virtual nodes
   - Re-sorts ring after changes

4. **FNV Hash with Mixing** ✓
   - Uses FNV-1a + MurmurHash3-style mixing (lines 90-98)
   - Better distribution than simple hash

**VERDICT: VERIFIED** - Consistent hashing with virtual nodes implemented

---

### CLAIM 8: Sub-second leader failover

**ANALYSIS (Cannot measure without Go runtime):**

Configuration in `node/raft/cluster.go`:
```go
ElectionTimeout:   300 * time.Millisecond
HeartbeatInterval: 100 * time.Millisecond
```

**Expected Failover Time:**
- Election timeout: 300ms (randomized)
- Maximum wait: ~600ms (timeout + election round)
- **LIKELY VERIFIED** based on configuration

**What Would Happen:**
1. Leader sends heartbeats every 100ms
2. If leader fails, followers wait 300-600ms (randomized timeout)
3. First follower to timeout starts election
4. Election completes in 1-2 RTTs (~10-50ms on localhost)
5. **Total: 310-650ms typical, well under 1 second**

**Code Evidence:**
- `node.go` line 110: Election starts when timer fires
- `node.go` line 139: Leader elected immediately upon majority vote
- Fast path: no network retries, immediate state transition

**VERDICT: LIKELY VERIFIED** - Configuration supports <1s failover, but cannot measure without running

---

### CLAIM 9: Zero data loss under crash-recovery and kill -9 testing

**ANALYSIS (Cannot test without Go runtime):**

**Evidence from Code:**

1. **WAL Guarantees** ✓
   - File: `engine/src/wal.cpp` line 73-84
   - Every SET/DELETE written to WAL **before** applying to hash table
   - `fsync()` forces disk write before returning
   - Replay on restart recovers all acknowledged writes

2. **Raft Commit Protocol** ✓
   - File: `node/raft/node.go` line 212-227
   - Log entries only committed after **majority replication**
   - `Propose()` returns index/term immediately (line 253)
   - Entry applied to state machine only after commit (line 234-246)

3. **Potential Issues Found:**

   **ISSUE 1: Raft doesn't persist log before replication** ⚠️
   - `Propose()` appends to in-memory log only (line 263)
   - No `LogStore.Append()` call before replication
   - If leader crashes before majority replicates, write is lost
   - **This violates zero data loss claim for acknowledged writes**

   **ISSUE 2: StateStore not called in elections** ⚠️
   - `startElection()` increments `currentTerm` and sets `votedFor` in memory
   - No `StateStore.SetTerm()` or `StateStore.SetVotedFor()` calls
   - If node crashes during election, could double-vote on restart

   **ISSUE 3: FileStateStore fsync missing** ⚠️
   - File: `node/raft/storage.go` line 123-137
   - `persist()` writes JSON but doesn't call `fsync()`
   - `os.Rename()` is atomic but doesn't guarantee durability
   - Crash before OS flushes = lost state

**VERDICT: CONTRADICTED** - Code inspection reveals:
- C++ WAL is durable (fsync present)
- Raft log persistence is **not implemented** (writes only to memory)
- Raft state persistence **does not fsync**
- Zero data loss claim is **FALSE** for acknowledged Raft writes

---

## Testing Limitations

**Cannot test without Go installation:**
- Leader election timing
- Actual failover measurements  
- Kill -9 recovery tests
- Data loss scenarios
- Minority partition behavior

**What we verified:**
- Code structure and algorithms
- Configuration parameters
- Interface contracts
- C++ layer persistence (WAL tests passed)
- Raft layer persistence **gaps identified**

---

## Summary

| Claim | Status | Evidence |
|-------|--------|----------|
| Raft from scratch | ✅ VERIFIED | No external libs, hand-written election + replication |
| WAL persistence | ✅ VERIFIED | fsync present, tests pass, replay works |
| Snapshots | ✅ VERIFIED | CRC validation, truncate-after-snapshot |
| Consistent hashing | ✅ VERIFIED | Virtual nodes, binary search, dynamic membership |
| Sub-second failover | ⚠️ LIKELY | 300ms election timeout, but not measured |
| Zero data loss | ❌ CONTRADICTED | Raft log not persisted before replication, fsync missing in StateStore |

---

## Critical Bugs Found

1. **Raft Log Not Persisted**: `Propose()` doesn't call `LogStore.Append()` before replication
2. **State Not Persisted**: Election doesn't call `StateStore.SetTerm()`  
3. **No Fsync in FileStateStore**: `persist()` doesn't force disk flush
4. **Consequence**: Acknowledged writes can be lost on leader crash before replication completes

---

## Interviewer Probe Points

1. "Show me where Raft log entries are persisted to disk before replication"
   - **Answer**: They're not. This is a bug.

2. "What happens if the leader crashes after Propose() returns but before majority replicates?"
   - **Answer**: Write is lost. Client thinks it succeeded but it's gone.

3. "Walk me through a kill -9 recovery scenario"
   - **Answer**: Only C++ WAL recovers. Raft log is memory-only.

4. "How do you prevent double-voting after crash during election?"
   - **Answer**: StateStore exists but isn't called during elections.

5. "What's your fsync strategy?"
   - **Answer**: C++ WAL has it. Raft persistence doesn't.
