#pragma once

#include <boost/asio.hpp>
#include <boost/beast.hpp>
#include <boost/beast/websocket.hpp>
#include <boost/asio/awaitable.hpp>
#include <nlohmann/json.hpp>
#include <unordered_map>
#include <unordered_set>
#include <mutex>
#include <memory>
#include <iostream>

namespace ws {

    using tcp = boost::asio::ip::tcp;

    // Forward declaration to break circular dependency
    class websocket_session;

    class SessionManager {
    public:
        static SessionManager& instance();

        boost::asio::awaitable<void> register_session(
            const std::string& demon_host_id,
            std::shared_ptr<websocket_session> session);

        boost::asio::awaitable<void> remove_session(
            const std::string& demon_host_id,
            std::shared_ptr<websocket_session> session);

        boost::asio::awaitable<void> remove_server_sessions(const std::string& demon_host_id);

        boost::asio::awaitable<std::shared_ptr<websocket_session>> get_active_session(
            const std::string& demon_host_id);

        boost::asio::awaitable<bool> is_online(const std::string& demon_host_id) const;

        template <typename T>
        boost::asio::awaitable<void> broadcast(const T& obj);

        template <typename T>
        boost::asio::awaitable<void> send_to_server(const std::string& demon_host_id, const T& obj);

    private:
        SessionManager() = default;
        ~SessionManager() = default;

        mutable std::mutex mutex_;
        std::unordered_map<std::string, std::unordered_set<std::shared_ptr<websocket_session>>> sessions_;
        std::unordered_map<std::string, std::string> activated_demon_host;
    };



    // --------------------------
    // websocket_session class
    // --------------------------

    boost::asio::awaitable<bool> authenticate(
        boost::beast::http::request<boost::beast::http::string_body>& req);

    class websocket_session : public std::enable_shared_from_this<websocket_session> {
        boost::beast::websocket::stream<boost::beast::tcp_stream> ws_;
        boost::beast::flat_buffer buffer_;
        bool is_open_ = false;

    public:
        explicit websocket_session(boost::asio::ip::tcp::socket&& socket)
            : ws_(std::move(socket)) {}

        // Entry coroutine
        boost::asio::awaitable<void> run(
            boost::beast::http::request<boost::beast::http::string_body> req);

        template <typename T>
        boost::asio::awaitable<void> safe_write(const T& obj);

    private:
        boost::asio::awaitable<void> listen_loop();
        boost::asio::awaitable<void> close_session_async(const std::string& reason = "Normal");
    };



} // namespace ws