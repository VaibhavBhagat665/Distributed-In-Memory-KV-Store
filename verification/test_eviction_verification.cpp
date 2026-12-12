#include "../engine/include/hash_table.h"
#include <iostream>
#include <chrono>
#include <thread>
#include <cassert>

using namespace kvstore;

void test_lru_exact_eviction_order() {
    std::cout << "Test: LRU Exact Eviction Order..." << std::endl;
    
    // Memory limit: 100 bytes, each value is ~20 bytes, so max 5 entries
    HashTable ht(16, 100, EvictionPolicy::LRU);
    
    // Insert 5 entries (order: 1, 2, 3, 4, 5)
    for (int i = 1; i <= 5; i++) {
        ValueEntry entry("value" + std::to_string(i));
        ht.insert("key" + std::to_string(i), entry);
        std::this_thread::sleep_for(std::chrono::milliseconds(10)); // Ensure different timestamps
    }
    
    std::cout << "  Inserted 5 entries in order: key1, key2, key3, key4, key5" << std::endl;
    assert(ht.size() == 5);
    
    // Access key1 to make it most recent (order now: 2, 3, 4, 5, 1)
    auto r1 = ht.get("key1");
    assert(r1.has_value());
    std::cout << "  Accessed key1 (now most recent)" << std::endl;
    
    // Insert key6 - should evict key2 (least recently used)
    ValueEntry entry6("value6");
    ht.insert("key6", entry6);
    std::cout << "  Inserted key6, triggering eviction" << std::endl;
    
    // Verify eviction order
    assert(ht.get("key2").has_value() == false); // key2 should be evicted
    assert(ht.get("key1").has_value() == true);  // key1 should still exist
    assert(ht.get("key3").has_value() == true);  // key3 should still exist
    assert(ht.get("key6").has_value() == true);  // key6 should exist
    
    std::cout << "  ✓ Verified: key2 (least recent) was evicted" << std::endl;
    std::cout << "  ✓ Verified: key1, key3, key6 still present" << std::endl;
    std::cout << "  PASSED" << std::endl;
}

void test_lfu_exact_eviction_order() {
    std::cout << "\nTest: LFU Exact Eviction Order..." << std::endl;
    
    // Memory limit: 100 bytes
    HashTable ht(16, 100, EvictionPolicy::LFU);
    
    // Insert 5 entries
    for (int i = 1; i <= 5; i++) {
        ValueEntry entry("value" + std::to_string(i));
        ht.insert("key" + std::to_string(i), entry);
    }
    
    std::cout << "  Inserted 5 entries" << std::endl;
    
    // Access key1: 10 times, key2: 5 times, key3: 2 times, key4: 1 time, key5: 1 time
    for (int i = 0; i < 10; i++) ht.get("key1");
    for (int i = 0; i < 5; i++) ht.get("key2");
    for (int i = 0; i < 2; i++) ht.get("key3");
    ht.get("key4");
    
    std::cout << "  Access frequencies: key1=10, key2=5, key3=2, key4=1, key5=0" << std::endl;
    
    // Insert key6 - should evict key5 (frequency=0, least frequent)
    ValueEntry entry6("value6");
    ht.insert("key6", entry6);
    std::cout << "  Inserted key6, triggering eviction" << std::endl;
    
    // Verify key5 is evicted (lowest frequency)
    assert(ht.get("key5").has_value() == false);
    assert(ht.get("key1").has_value() == true);
    assert(ht.get("key2").has_value() == true);
    
    std::cout << "  ✓ Verified: key5 (frequency=0, least frequent) was evicted" << std::endl;
    
    // Insert key7 - should evict key4 (frequency=1, second least frequent)
    ValueEntry entry7("value7");
    ht.insert("key7", entry7);
    
    assert(ht.get("key4").has_value() == false);
    std::cout << "  ✓ Verified: key4 (frequency=1) was evicted next" << std::endl;
    std::cout << "  PASSED" << std::endl;
}

void test_ttl_precise_timing() {
    std::cout << "\nTest: TTL Precise Timing..." << std::endl;
    
    HashTable ht(16, 1024 * 1024);
    
    // Insert key with 500ms TTL
    auto now = std::chrono::steady_clock::now();
    uint64_t ttl_ns = 500 * 1000 * 1000; // 500ms in nanoseconds
    uint64_t expiry = std::chrono::duration_cast<std::chrono::nanoseconds>(
        now.time_since_epoch()
    ).count() + ttl_ns;
    
    ValueEntry entry("value1");
    entry.expiry_ns = expiry;
    ht.insert("key1", entry);
    
    std::cout << "  Inserted key1 with 500ms TTL" << std::endl;
    
    // Verify it exists immediately
    auto result1 = ht.get("key1");
    assert(result1.has_value());
    std::cout << "  ✓ Key1 exists at t=0ms" << std::endl;
    
    // Wait 300ms - should still exist
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    auto result2 = ht.get("key1");
    assert(result2.has_value());
    std::cout << "  ✓ Key1 still exists at t=300ms" << std::endl;
    
    // Wait another 300ms (total 600ms) - should be expired
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    auto result3 = ht.get("key1");
    assert(result3.has_value() == false);
    std::cout << "  ✓ Key1 expired at t=600ms (lazy expiration)" << std::endl;
    std::cout << "  PASSED" << std::endl;
}

void test_ttl_active_scanner() {
    std::cout << "\nTest: TTL Active Scanner..." << std::endl;
    
    HashTable ht(16, 1024 * 1024);
    
    // Start TTL scanner with 50ms interval
    ht.start_ttl_scanner(50);
    std::cout << "  Started TTL scanner (50ms interval)" << std::endl;
    
    // Insert 20 keys with 200ms TTL
    auto now = std::chrono::steady_clock::now();
    uint64_t ttl_ns = 200 * 1000 * 1000; // 200ms
    uint64_t expiry = std::chrono::duration_cast<std::chrono::nanoseconds>(
        now.time_since_epoch()
    ).count() + ttl_ns;
    
    for (int i = 0; i < 20; i++) {
        ValueEntry entry("value" + std::to_string(i));
        entry.expiry_ns = expiry;
        ht.insert("key" + std::to_string(i), entry);
    }
    
    std::cout << "  Inserted 20 keys with 200ms TTL" << std::endl;
    size_t initial_count = ht.size();
    assert(initial_count == 20);
    
    // Wait 100ms - all should still exist
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    std::cout << "  After 100ms: " << ht.size() << " keys remain" << std::endl;
    
    // Wait 200ms more (total 300ms) - scanner should have removed expired keys
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    size_t final_count = ht.size();
    std::cout << "  After 300ms: " << final_count << " keys remain" << std::endl;
    
    // Scanner should have cleaned up most/all expired keys
    assert(final_count < initial_count);
    std::cout << "  ✓ Active scanner removed " << (initial_count - final_count) << " expired keys" << std::endl;
    
    ht.stop_ttl_scanner();
    std::cout << "  PASSED" << std::endl;
}

void test_ttl_mixed_expiry() {
    std::cout << "\nTest: TTL Mixed Expiry Times..." << std::endl;
    
    HashTable ht(16, 1024 * 1024);
    auto now = std::chrono::steady_clock::now();
    uint64_t now_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
        now.time_since_epoch()
    ).count();
    
    // Insert keys with different TTLs
    ValueEntry entry1("value1");
    entry1.expiry_ns = now_ns + 100 * 1000 * 1000; // 100ms
    ht.insert("key1", entry1);
    
    ValueEntry entry2("value2");
    entry2.expiry_ns = now_ns + 300 * 1000 * 1000; // 300ms
    ht.insert("key2", entry2);
    
    ValueEntry entry3("value3");
    entry3.expiry_ns = 0; // No expiry
    ht.insert("key3", entry3);
    
    std::cout << "  Inserted: key1(100ms TTL), key2(300ms TTL), key3(no TTL)" << std::endl;
    
    // Wait 150ms
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    
    assert(ht.get("key1").has_value() == false); // Expired
    assert(ht.get("key2").has_value() == true);  // Still valid
    assert(ht.get("key3").has_value() == true);  // Never expires
    
    std::cout << "  ✓ After 150ms: key1 expired, key2 and key3 still valid" << std::endl;
    
    // Wait 200ms more (total 350ms)
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    
    assert(ht.get("key2").has_value() == false); // Now expired
    assert(ht.get("key3").has_value() == true);  // Still never expires
    
    std::cout << "  ✓ After 350ms: key2 expired, key3 still valid" << std::endl;
    std::cout << "  PASSED" << std::endl;
}

int main() {
    std::cout << "===========================================" << std::endl;
    std::cout << "   EVICTION & TTL VERIFICATION TESTS" << std::endl;
    std::cout << "===========================================" << std::endl;
    
    test_lru_exact_eviction_order();
    test_lfu_exact_eviction_order();
    test_ttl_precise_timing();
    test_ttl_active_scanner();
    test_ttl_mixed_expiry();
    
    std::cout << "\n===========================================" << std::endl;
    std::cout << "   ALL VERIFICATION TESTS PASSED ✓" << std::endl;
    std::cout << "===========================================" << std::endl;
    
    return 0;
}
