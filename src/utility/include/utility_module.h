#pragma once

#include <iostream>
#include <string>
#include <chrono>
#include <mutex>
#include <atomic>
#include <thread>

using namespace std;

namespace utility{

    namespace id_gen{
        class SnowflakeIDGenerator {
            public:
                explicit SnowflakeIDGenerator(uint64_t machineID);
                uint64_t generateID();
            
            private:
                uint64_t currentTimestamp();
            
                static constexpr uint64_t epoch = 1640995200000;
                static constexpr uint64_t machineIDBits = 10;
                static constexpr uint64_t sequenceBits = 12;
                static constexpr uint64_t maxMachineID = (1 << machineIDBits) - 1;
                static constexpr uint64_t maxSequence = (1 << sequenceBits) - 1;
            
                uint64_t machineID;
                std::atomic<uint64_t> lastTimestamp;
                std::atomic<uint64_t> sequence;
                std::mutex mtx;
            };
    }


    namespace simple_id_gen{
        std::string getID();
        time_t now_time();
        std::string generateOTP();
    }


    namespace config{
        bool generate_rsa_keypair(const std::string& private_path, const std::string& public_path);
    }

}