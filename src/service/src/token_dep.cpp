#include <iostream>
#include <string>
#include <memory>
#include <functional>
#include <sstream>
#include <fstream>
#include <mutex>
#include <thread>
#include <filesystem>

#include <token_dep.h>
#include <utility_module.h>

#include <jwt-cpp/jwt.h>

using namespace std;

namespace token_dep{

    static std::string private_key;
    static std::string public_key;
    static std::once_flag flag;

    void load_keys() {
        std::call_once(flag, [] {
            const auto key_dir = std::filesystem::current_path() / "../assets";

            std::ifstream priv_file(key_dir / "private.pem");
            std::ifstream pub_file(key_dir / "public.pem");

            if (!priv_file || !pub_file) {
                throw std::runtime_error("Missing PEM key files in assets directory");
            }

            std::stringstream priv_buffer, pub_buffer;
            priv_buffer << priv_file.rdbuf();
            pub_buffer << pub_file.rdbuf();

            private_key = priv_buffer.str();
            public_key = pub_buffer.str();
        });
    }



    const std::string& get_private_key() {
        load_keys(); 
        return private_key;
    }


    const std::string& get_public_key() {
        load_keys();
        return public_key;
    }



bool token_validity(const std::string& token, std::function<void(std::string, std::string)> callback) {
    try {
        token_dep::load_keys();

        auto decoded = jwt::decode(token);

        auto verifier = jwt::verify()
            .allow_algorithm(jwt::algorithm::rs256(token_dep::get_public_key(), "", "", ""))
            .with_issuer("auth0");

        verifier.verify(decoded);

        const std::string id = decoded.get_payload_claim("id").as_string();
        const std::string session_id = decoded.get_payload_claim("session_id").as_string();
        
        if (callback) callback(id, session_id);

        return true;
    } catch (const std::exception& e) {
        std::cerr << "[auth] Token verification failed: " << e.what() << "\n";
        return false;
    }
}







std::string token_signer(const std::string& id, const std::string& session_id) {
    try {
        token_dep::load_keys();

        auto now = std::chrono::system_clock::now();
        auto exp = now + std::chrono::hours(1);

        return jwt::create()
            .set_issuer("auth0")
            .set_type("JWT")
            .set_payload_claim("id", jwt::claim(id))
            .set_payload_claim("session_id", jwt::claim(session_id))
            .set_issued_at(now)
            .set_expires_at(exp)
            .set_id(utility::simple_id_gen::getID())
            .sign(jwt::algorithm::rs256("", token_dep::get_private_key(), "", ""));
            // First "" is for public key (not needed for signing), second is private key
    } catch (const std::exception& e) {
        std::cerr << "[auth] Token signing failed: " << e.what() << "\n";
        return "";
    }
}



std::string refresh_token_signer(const std::string& id,const std::string& session_id){
    try{

        token_dep::load_keys();

        auto now = std::chrono::system_clock::now();
        auto exp = now + std::chrono::hours(24 * 7);

        return jwt::create()
            .set_issuer("auth0")
            .set_type("JWT")
            .set_payload_claim("id", jwt::claim(id))
            .set_payload_claim("session_id", jwt::claim(session_id))
            .set_issued_at(now)
            .set_expires_at(exp)
            .set_id(utility::simple_id_gen::getID())
            .sign(jwt::algorithm::rs256("", token_dep::get_private_key(), "", ""));

    } catch(const std::exception& error){
        std::cerr << "[X-Refresh-Token] signing failed: " << error.what() << "\n";
        return "";
    }
}



}
