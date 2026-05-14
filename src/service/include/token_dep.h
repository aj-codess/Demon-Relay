#pragma once 

#include <iostream>
#include <string>
#include <memory>
#include <functional>
#include <fstream>
#include <thread>

using namespace std;


namespace token_dep{

    bool token_validity(const std::string& token, std::function<void(std::string, std::string)> callback);

    std::string token_signer(const std::string& id, const std::string& session_id);

    std::string refresh_token_signer(const std::string& id,const std::string& session_id);

}