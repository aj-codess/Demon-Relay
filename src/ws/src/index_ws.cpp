#include <iostream>
#include <string>
#include <optional>

#include <boost/asio.hpp>
#include <boost/beast.hpp>
#include <boost/asio/awaitable.hpp>

#include <index_ws.h>
#include <auth.h>
#include <token_dep.h>

using namespace std;

namespace ws{

    boost::asio::awaitable<bool> authenticate(boost::beast::http::request<boost::beast::http::string_body>& req){
        try{

            //boost::beast::http::response<boost::beast::http::string_body> dummy;
            
            auto demon_host_header=req[boost::beast::http::field::authorization];

            if(!demon_host_header.empty()){

                std::string auth_value(demon_host_header.date(),demon_host_header.size());
                const std::string prefix = "Bearer ";

                if(auth_value.rfind(prefix,0) != 0) co_return false;

                std::string token = auth_value.substr(prefix.size());

                bool isValid = token_dep::token_validity(token,[&](std::string id,std::string session_id){

                    req.set("demon_host_id",id);
                    req.set("demon_host_session",session_id);

                });

                if(!isValid) co_return false;

                co_return true;
                
            } else{

                co_return false;

            };

        } catch(const std::exception& error){
            cerr<<"Internal Server Error Authenticating Host Endpoint In the Websocket - "<<error.what()<<"\n";
        };
        co_return false;
    }


    boost::asio::awaitable<void> websocket_session::run(
    boost::beast::http::request<boost::beast::http::string_body> req)
{
    try {
        bool isAuthentic = co_await ws::authenticate(req);

        if (!isAuthentic) {
            co_await close_session_async("Unauthorized");
            co_return;
        }

        co_await ws_.async_accept(req, boost::asio::use_awaitable);

        co_await SessionManager::instance().register_session(req["demon_host_id"], shared_from_this());

        is_open_ = true;
        std::cout << "[WS] Connection accepted from "
                  << ws_.next_layer().socket().remote_endpoint() << "\n";

        co_await listen_loop();
    }
    catch (const std::exception& e) {
        std::cout << "[WS] Exception during accept: " << e.what() << "\n";
    }

    co_return;
}




template <typename T>
boost::asio::awaitable<void> websocket_session::safe_write(const T& obj)
{
    try {
        std::string message;

        if constexpr (std::is_same_v<T, std::string>)
            message = obj;
        else if constexpr (std::is_same_v<T, nlohmann::json>)
            message = obj.dump();
        else
            message = convert_to_json(obj).dump();  // custom converter

        co_await ws_.async_write(boost::asio::buffer(message), boost::asio::use_awaitable);
    }
    catch (const std::exception& e) {
        std::cout << "[WS] Write exception: " << e.what() << "\n";
    }

    co_return;
}


    


boost::asio::awaitable<void> websocket_session::listen_loop()
{
    try {
        for (;;) {
            boost::system::error_code ec;
            std::size_t bytes = co_await ws_.async_read(
                buffer_,
                boost::asio::redirect_error(boost::asio::use_awaitable, ec));

            if (ec == boost::beast::websocket::error::closed) {
                std::cout << "[WS] Closed cleanly\n";
                break;
            }

            if (ec) {
                std::cout << "[WS] Read error: " << ec.message() << "\n";
                break;
            }

            auto message = boost::beast::buffers_to_string(buffer_.data());
            buffer_.consume(buffer_.size());

            std::cout << "[WS] Received (" << bytes << " bytes): " << message << "\n";

            co_await safe_write("Echo: " + message);
        }
    }
    catch (const std::exception& e) {
        std::cout << "[WS] Exception in listen_loop: " << e.what() << "\n";
    }

    co_await close_session_async();
    co_return;
}


boost::asio::awaitable<void> websocket_session::close_session_async(const std::string& reason)
{
    try{

        if (!is_open_) co_return;

        boost::system::error_code ec;
        co_await ws_.async_close(
            boost::beast::websocket::close_reason(reason),
            boost::asio::redirect_error(boost::asio::use_awaitable, ec));

        if (ec)
            std::cout << "[WS] Close error: " << ec.message() << "\n";
        else
            std::cout << "[WS] Connection closed (" << reason << ")\n";

        is_open_ = false;

    } catch(const std::exception& error){
        cerr<<"Internal Socket Error Closing Session - "<<error.what()<<"\n";
    };
    co_return;
}



// --------------------------
// SessionManager methods
// --------------------------

SessionManager& SessionManager::instance()
{
    static SessionManager instance;
    return instance;
}



boost::asio::awaitable<void> SessionManager::register_session(
    const std::string& demon_host_id,
    std::shared_ptr<websocket_session> session)
{
    try{

        std::lock_guard<std::mutex> lock(mutex_);

        sessions_[demon_host_id].insert(std::move(session));

        cout<<"Session Registered successfully "<<"\n";

    } catch(const std::exception& error){
        cerr<<"Internal Socket error Registering session - "<<error.what()<<"\n";
    };
    co_return;
}




boost::asio::awaitable<void> SessionManager::remove_session(
    const std::string& demon_host_id,
    std::shared_ptr<websocket_session> session)
{
    try{

        std::lock_guard<std::mutex> lock(mutex_);

        auto it = sessions_.find(demon_host_id);

        if (it != sessions_.end()) {

            it->second.erase(session);

            if (it->second.empty()) sessions_.erase(it);

        };

    } catch(const std::exception& error){
        cerr<<"Internal Socket Error Removing Session - "<<error.what()<<"\n";
    };
    co_return;
}




boost::asio::awaitable<void> SessionManager::remove_server_sessions(const std::string& demon_host_id)
{
    try{

        std::lock_guard<std::mutex> lock(mutex_);
        sessions_.erase(demon_host_id);

    } catch(const std::exception& error){
        cerr<<"Internal Socket Error Removing User Sessions - "<<error.what()<<"\n";
    };
    co_return;
}




boost::asio::awaitable<std::shared_ptr<websocket_session>>
SessionManager::get_active_session(const std::string& demon_host_id)
{
    try{

        std::lock_guard<std::mutex> lock(mutex_);

        auto it = sessions_.find(demon_host_id);

        if (it != sessions_.end() && !it->second.empty())
            co_return *it->second.begin();

    } catch(const std::exception& error){
        cerr<<"Internal Socket Error Getting Active Session - "<<error.what()<<"\n";
    };
    co_return nullptr;
}




boost::asio::awaitable<bool> SessionManager::is_online(const std::string& demon_host_id) const
{
    try{

        std::lock_guard<std::mutex> lock(mutex_);
        co_return sessions_.count(demon_host_id) > 0;

    } catch(const std::exception& error){
        cerr<<"Internal Socket Error Checking For Server Activeness - "<<error.what()<<"\n";
    };
    co_return false;
}




// Template definitions
template <typename T>
boost::asio::awaitable<void> SessionManager::broadcast(const T& obj)
{
    try {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& [_, user_sessions] : sessions_) {
            for (auto& session : user_sessions) {
                if (session) co_await session->safe_write(obj);
            }
        }
    }
    catch (const std::exception& error) {
        std::cerr << "Internal Server Error Making Broadcast Over Websocket - "
                  << error.what() << "\n";
    }
    co_return;
}





template <typename T>
boost::asio::awaitable<void> SessionManager::send_to_server(
    const std::string& demon_host_id, const T& obj)
{
    try {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = sessions_.find(demon_host_id);
        if (it == sessions_.end()) co_return;

        for (auto& session : it->second) {
            if (session) co_await session->safe_write(obj);
        }
    }
    catch (const std::exception& error) {
        std::cerr << "Internal Server Error Sending Via Ws - "
                  << error.what() << "\n";
    };
    co_return;
}


}