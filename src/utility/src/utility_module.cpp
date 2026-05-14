#include <iostream>
#include <string>
#include <chrono>
#include <mutex>
#include <atomic>
#include <thread>
#include <random>

#include <openssl/evp.h>
#include <openssl/pem.h>
#include <filesystem>
#include <fstream>

#include <utility_module.h>

#define SERVER_NAME DEMON_RELAY

using namespace std;

namespace utility{

    namespace id_gen{

        // Define the private helper method
        uint64_t SnowflakeIDGenerator::currentTimestamp() {
            return std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::system_clock::now().time_since_epoch()).count();
        }
        
        // Constructor
        SnowflakeIDGenerator::SnowflakeIDGenerator(uint64_t machineID)
            : machineID(machineID), lastTimestamp(0), sequence(0) {
            if (machineID > maxMachineID) {
                throw std::invalid_argument("Machine ID exceeds max limit.");
            }
        }
        
        // generateID implementation
        uint64_t SnowflakeIDGenerator::generateID() {
            std::lock_guard<std::mutex> lock(mtx);
            uint64_t timestamp = currentTimestamp();
        
            if (timestamp == lastTimestamp) {
                sequence = (sequence + 1) & maxSequence;
                if (sequence == 0) {
                    // Wait for next millisecond
                    while (timestamp <= lastTimestamp) {
                        timestamp = currentTimestamp();
                    }
                }
            } else {
                sequence = 0;
            }
        
            lastTimestamp = timestamp;
        
            return ((timestamp - epoch) << (machineIDBits + sequenceBits)) |
                   (machineID << sequenceBits) |
                   sequence;
        }
        
    }


    namespace simple_id_gen{
        
        std::string getID(){
            std::mutex mtx;
            std::lock_guard<std::mutex> locker(mtx);

            time_t time=now_time();
        
            return std::to_string(time);
        };


        time_t now_time(){

            auto current_time=std::chrono::system_clock::now();
        
            auto get_duration=current_time.time_since_epoch();
        
            auto get_in_milli=std::chrono::duration_cast<std::chrono::milliseconds>(get_duration).count();
        
            return get_in_milli;
        
        };


        std::string generateOTP() {
            std::random_device rd; 
            std::mt19937 gen(rd());
            std::uniform_int_distribution<> dist(10000, 99999);

            int otp = dist(gen);
            return std::to_string(otp);
        }

    }

    

    namespace config{

        bool generate_rsa_keypair(const std::string& private_path, const std::string& public_path) {

            // If files already exist, do nothing
        if (std::filesystem::exists(private_path) &&
            std::filesystem::exists(public_path)) {
            return true;
        };

        std::cout << "Keys not found. Generating new RSA keypair...\n";

            const int bits = 2048;

            EVP_PKEY_CTX* ctx = nullptr;
            EVP_PKEY* pkey = nullptr;

             // 1. Create context
            ctx = EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, nullptr);
            if (!ctx) {
                std::cerr << "Failed to create keygen context\n";
                return false;
            }

            // 2. Initialize key generation
            if (EVP_PKEY_keygen_init(ctx) <= 0 ||
                EVP_PKEY_CTX_set_rsa_keygen_bits(ctx, bits) <= 0 ||
                EVP_PKEY_keygen(ctx, &pkey) <= 0) {
                std::cerr << "RSA key generation failed\n";
                EVP_PKEY_CTX_free(ctx);
                return false;
            }

            // 3. Ensure output directories exist
            std::filesystem::create_directories(std::filesystem::path(private_path).parent_path());
            std::filesystem::create_directories(std::filesystem::path(public_path).parent_path());

            // 4. Write private key to file
            FILE* priv_fp = fopen(private_path.c_str(), "wb");
            if (!priv_fp || !PEM_write_PrivateKey(priv_fp, pkey, nullptr, nullptr, 0, nullptr, nullptr)) {
                std::cerr << "Failed to write private key\n";
                if (priv_fp) fclose(priv_fp);
                EVP_PKEY_free(pkey);
                EVP_PKEY_CTX_free(ctx);
                return false;
            }
            fclose(priv_fp);

            // 5. Write public key to file
            FILE* pub_fp = fopen(public_path.c_str(), "wb");
            if (!pub_fp || !PEM_write_PUBKEY(pub_fp, pkey)) {
                std::cerr << "Failed to write public key\n";
                if (pub_fp) fclose(pub_fp);
                EVP_PKEY_free(pkey);
                EVP_PKEY_CTX_free(ctx);
                return false;
            }
            fclose(pub_fp);

            // 6. Cleanup
            EVP_PKEY_free(pkey);
            EVP_PKEY_CTX_free(ctx);
            return true;
        }

    }

}