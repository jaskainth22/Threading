/*
So the context of this is, we should use threads as much as possible.
They make our programs run faster.
While using threads we should be very careful with how common variables are shared across the threads.
Use proper locking using mutex and semaphores on shared variables.

Also try to split the work equally between the threads. The work distriburtion should be equal.
If work distribution is not equal, some threads will sit idle while others are working.
*/


#include <iostream>
#include <vector>
#include <thread>
#include <chrono>
#include <mutex>
#include <atomic>
#include <cmath>
#include <iomanip>

class MultiThreadedPrimeCounter {
private:
    static std::mutex printMutex;
    static std::mutex workMutex;
    static std::atomic<long long> nextChunk;
    static std::atomic<long long> totalPrimesFound;
    
    // Simple primality test for a single number
    static bool isPrime(long long n) {
        if (n < 2) return false;
        if (n == 2) return true;
        if (n % 2 == 0) return false;
        
        for (long long i = 3; i * i <= n; i += 2) {
            if (n % i == 0) return false;
        }
        return true;
    }
    
public:
    struct ThreadResult {
        int threadId;
        long long start;
        long long end;
        long long primeCount;
        long long executionTimeMs;
    };
    
    struct ChunkResult {
        int threadId;
        int chunksProcessed;
        long long primeCount;
        long long executionTimeMs;
        std::vector<std::pair<long long, long long>> processedRanges;
    };
    
    static void countPrimesInRange(int threadId, long long start, long long end, 
                                 std::vector<ThreadResult>& results) {
        auto startTime = std::chrono::high_resolution_clock::now();
        
        long long count = 0;
        
        // Handle edge case for thread starting at 1
        long long current = (start == 1) ? 2 : start;
        
        // Make sure we start with an odd number (except for 2)
        if (current > 2 && current % 2 == 0) {
            current++;
        }
        
        // Check 2 separately if it's in our range
        if (start <= 2 && end >= 2) {
            count++;
        }
        
        // Check odd numbers only (except 2)
        for (long long i = (current > 2) ? current : 3; i <= end; i += 2) {
            if (isPrime(i)) {
                count++;
            }
        }
        
        auto endTime = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime);
        
        // Store results
        results[threadId] = {threadId, start, end, count, duration.count()};
        
        // Thread-safe printing
        {
            std::lock_guard<std::mutex> lock(printMutex);
            std::cout << "Thread " << threadId << ": Range [" << start << " - " << end 
                      << "] found " << count << " primes in " << duration.count() 
                      << " ms" << std::endl;
        }
    }
    
    // Work-stealing thread function for better load balancing
    static void countPrimesWorkStealing(int threadId, long long limit, long long chunkSize, 
                                      std::vector<ChunkResult>& results) {
        auto startTime = std::chrono::high_resolution_clock::now();
        
        long long localPrimeCount = 0;
        int chunksProcessed = 0;
        std::vector<std::pair<long long, long long>> processedRanges;
        
        while (true) {
            // Get next chunk atomically
            long long chunkStart = nextChunk.fetch_add(chunkSize);
            if (chunkStart > limit) break;
            
            long long chunkEnd = std::min(chunkStart + chunkSize - 1, limit);
            processedRanges.push_back({chunkStart, chunkEnd});
            
            // Count primes in this chunk
            long long chunkPrimes = 0;
            
            // Handle edge case for chunk starting at 1
            long long current = (chunkStart == 1) ? 2 : chunkStart;
            
            // Make sure we start with an odd number (except for 2)
            if (current > 2 && current % 2 == 0) {
                current++;
            }
            
            // Check 2 separately if it's in our range
            if (chunkStart <= 2 && chunkEnd >= 2) {
                chunkPrimes++;
            }
            
            // Check odd numbers only (except 2)
            for (long long i = (current > 2) ? current : 3; i <= chunkEnd; i += 2) {
                if (isPrime(i)) {
                    chunkPrimes++;
                }
            }
            
            localPrimeCount += chunkPrimes;
            chunksProcessed++;
            
            // Print progress for this chunk
            {
                std::lock_guard<std::mutex> lock(printMutex);
                std::cout << "Thread " << threadId << ": Chunk [" << chunkStart << " - " 
                          << chunkEnd << "] found " << chunkPrimes << " primes" << std::endl;
            }
        }
        
        auto endTime = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime);
        
        // Store results
        results[threadId] = {threadId, chunksProcessed, localPrimeCount, duration.count(), processedRanges};
        
        // Add to global count
        totalPrimesFound.fetch_add(localPrimeCount);
        
        {
            std::lock_guard<std::mutex> lock(printMutex);
            std::cout << "Thread " << threadId << " completed: " << chunksProcessed 
                      << " chunks, " << localPrimeCount << " primes, " 
                      << duration.count() << " ms" << std::endl;
        }
    }
    
    static long long countPrimesMultiThreaded(long long limit, int numThreads) {
        // Reset global variables
        nextChunk.store(1);
        totalPrimesFound.store(0);
        
        // Use smaller chunks for better load balancing
        long long chunkSize = std::max(1000LL, limit / (numThreads * 100));
        
        std::vector<std::thread> threads;
        std::vector<ChunkResult> results(numThreads);
        
        std::cout << "Starting " << numThreads << " threads with work-stealing approach..." << std::endl;
        std::cout << "Chunk size: " << chunkSize << std::endl;
        std::cout << "Estimated chunks: " << (limit / chunkSize) + 1 << std::endl << std::endl;
        
        // Create and start threads
        for (int i = 0; i < numThreads; ++i) {
            threads.emplace_back(countPrimesWorkStealing, i, limit, chunkSize, std::ref(results));
        }
        
        // Wait for all threads to complete
        for (auto& thread : threads) {
            thread.join();
        }
        
        return totalPrimesFound.load();
    }
    
    static void printWorkStealingSummary(const std::vector<ChunkResult>& results) {
        std::cout << "\n=== Work-Stealing Thread Summary ===" << std::endl;
        std::cout << "Thread ID | Chunks | Primes Found | Time (ms) | Efficiency" << std::endl;
        std::cout << "----------|--------|--------------|-----------|----------" << std::endl;
        
        long long totalTime = 0;
        long long maxTime = 0;
        int totalChunks = 0;
        
        for (const auto& result : results) {
            totalTime += result.executionTimeMs;
            maxTime = std::max(maxTime, result.executionTimeMs);
            totalChunks += result.chunksProcessed;
            
            double efficiency = (maxTime > 0) ? (static_cast<double>(result.executionTimeMs) / maxTime) * 100 : 100;
            
            std::cout << "    " << result.threadId << "     |   " 
                      << std::setw(4) << result.chunksProcessed << " | " 
                      << std::setw(11) << result.primeCount << " | " 
                      << std::setw(8) << result.executionTimeMs << " | " 
                      << std::setw(6) << std::fixed << std::setprecision(1) << efficiency << "%" << std::endl;
        }
        
        std::cout << "\nTotal chunks processed: " << totalChunks << std::endl;
        std::cout << "Average thread execution time: " << totalTime / results.size() << " ms" << std::endl;
        std::cout << "Load balance efficiency: " << std::fixed << std::setprecision(1) 
                  << (static_cast<double>(totalTime / results.size()) / maxTime) * 100 << "%" << std::endl;
    }
    
    static void printThreadSummary(const std::vector<ThreadResult>& results) {
        std::cout << "\n=== Thread Execution Summary ===" << std::endl;
        std::cout << "Thread ID | Range Start | Range End   | Primes Found | Time (ms)" << std::endl;
        std::cout << "----------|-------------|-------------|--------------|----------" << std::endl;
        
        long long totalTime = 0;
        for (const auto& result : results) {
            std::cout << "    " << result.threadId << "     |  " 
                      << std::setw(10) << result.start << " | " 
                      << std::setw(10) << result.end << " | " 
                      << std::setw(11) << result.primeCount << " | " 
                      << std::setw(8) << result.executionTimeMs << std::endl;
            totalTime += result.executionTimeMs;
        }
        
        std::cout << "\nAverage thread execution time: " 
                  << totalTime / results.size() << " ms" << std::endl;
    }
    
    // Single-threaded version for comparison
    static long long countPrimesSingleThreaded(long long limit) {
        std::cout << "\n=== Single-Threaded Comparison ===" << std::endl;
        std::cout << "Counting primes from 1 to " << limit << " using single thread..." << std::endl;
        
        auto startTime = std::chrono::high_resolution_clock::now();
        
        long long count = 0;
        
        // Check 2 separately
        if (limit >= 2) {
            count++;
        }
        
        // Check odd numbers only (starting from 3)
        for (long long i = 3; i <= limit; i += 2) {
            if (isPrime(i)) {
                count++;
            }
        }
        
        auto endTime = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime);
        
        std::cout << "Single-threaded execution time: " << duration.count() << " ms" << std::endl;
        std::cout << "Single-threaded execution time: " << duration.count() / 1000.0 << " seconds" << std::endl;
        std::cout << "Prime numbers found: " << count << std::endl;
        
        return duration.count();
    }
};

std::mutex MultiThreadedPrimeCounter::printMutex;
std::mutex MultiThreadedPrimeCounter::workMutex;
std::atomic<long long> MultiThreadedPrimeCounter::nextChunk{1};
std::atomic<long long> MultiThreadedPrimeCounter::totalPrimesFound{0};

int main() {
    const long long LIMIT = 100000000; // 100 million
    const int NUM_THREADS = 8;
    
    std::cout << "Prime Counter Comparison: Multi-threaded vs Single-threaded" << std::endl;
    std::cout << "==========================================================" << std::endl;
    
    // === MULTI-THREADED VERSION ===
    std::cout << "\n=== Multi-threaded Version (8 threads) ===" << std::endl;
    
    // Start multi-threaded timing
    auto multiStart = std::chrono::high_resolution_clock::now();
    
    // Count primes using multiple threads with work-stealing
    long long totalPrimesMulti = MultiThreadedPrimeCounter::countPrimesMultiThreaded(LIMIT, NUM_THREADS);
    
    // End multi-threaded timing
    auto multiEnd = std::chrono::high_resolution_clock::now();
    auto multiDuration = std::chrono::duration_cast<std::chrono::milliseconds>(multiEnd - multiStart);
    
    std::cout << "\nWork-Stealing Multi-threaded Results:" << std::endl;
    std::cout << "Total prime numbers found: " << totalPrimesMulti << std::endl;
    std::cout << "Multi-threaded execution time: " << multiDuration.count() << " ms" << std::endl;
    std::cout << "Multi-threaded execution time: " << multiDuration.count() / 1000.0 << " seconds" << std::endl;
    
    // === SINGLE-THREADED VERSION ===
    long long singleDuration = MultiThreadedPrimeCounter::countPrimesSingleThreaded(LIMIT);
    
    // === PERFORMANCE COMPARISON ===
    std::cout << "\n=== Performance Comparison ===" << std::endl;
    std::cout << "Multi-threaded time: " << multiDuration.count() << " ms" << std::endl;
    std::cout << "Single-threaded time: " << singleDuration << " ms" << std::endl;
    
    if (singleDuration > 0) {
        double speedup = static_cast<double>(singleDuration) / multiDuration.count();
        double efficiency = (speedup / NUM_THREADS) * 100;
        
        std::cout << "Speedup: " << std::fixed << std::setprecision(2) << speedup << "x" << std::endl;
        std::cout << "Parallel efficiency: " << std::fixed << std::setprecision(1) << efficiency << "%" << std::endl;
        std::cout << "Time saved: " << (singleDuration - multiDuration.count()) << " ms" << std::endl;
    }
    
    return 0;
}