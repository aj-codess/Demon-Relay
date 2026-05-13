#pragma once

#include <iostream>
#include <string>
#include <global.h>
#include <high_network.h>

#include <thread>
#include <future>
#include <memory>
#include <functional>
#include <utility>

#include <boost/asio.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/asio/awaitable.hpp>
#include <boost/beast.hpp>

#include <index_ws.h>

using namespace std;

class low_network{
    private:
    boost::asio::io_context& ioc;
    boost::asio::ip::tcp::endpoint relay_endpoint;
    boost::asio::ip::tcp::acceptor l_acceptor;
    boost::asio::ip::tcp::resolver resolver;
    http_routeHandler http_route;
    bool isOpen;
    void open_acceptor();
    boost::asio::awaitable<void> accept_loop();
    boost::asio::awaitable<void> socket_handler(std::shared_ptr<boost::asio::ip::tcp::socket> socket);

    public:
    server_operands(boost::asio::io_context& context)
        : ioc(context), l_acceptor(context), resolver(context), isOpen(false) {

            cout<<"server Loaded "<<"\n";

        }

    void open_lis_con(const domain_dtl& domain_obj);
    bool get_status() const { return isOpen; };
}



void low_network::open_lis_con(const domain_dtl& domain_obj) {

    try {

        boost::asio::ip::tcp::resolver::results_type endpoints = resolver.resolve(domain_obj.host, domain_obj.port);

        auto port = endpoints.begin()->endpoint().port();

        relay_endpoint = boost::asio::ip::tcp::endpoint(boost::asio::ip::tcp::v6(), port);

        open_acceptor();

    } catch (const exception& e) {

        cout << "not a registered Host - " << e.what() << "\n";

    };

};


void low_network::open_acceptor() {

    try{
//listener acceptor - l_acceptor
        l_acceptor.open(relay_endpoint.protocol());

        l_acceptor.set_option(boost::asio::ip::v6_only(false));

        l_acceptor.bind(relay_endpoint);

        l_acceptor.listen();

        cout << "Server endpoint is - " << relay_endpoint << "\n";

        boost::asio::co_spawn(ioc,[this]() -> boost::asio::awaitable<void> {
            co_await this->accept_loop();
            co_return;
        },boost::asio::detached);

    } catch(std::exception& error){
        cout<<"Error opening and Accepting connection - "<<error.what()<<"\n";
    };
};



boost::asio::awaitable<void> low_network::accept_loop() {

    try {

        for (;;) {

            auto socket = std::make_shared<boost::asio::ip::tcp::socket>(ioc);

            co_await l_acceptor.async_accept(*socket, boost::asio::use_awaitable);

            if (socket->is_open()) {

                isOpen = true;
                
                std::cout << "Client accepted with remote endpoint - " << socket->remote_endpoint() << "\n";

                boost::asio::co_spawn(ioc, [this, socket]() -> boost::asio::awaitable<void> {

                    try {
                        co_await this->socket_handler(socket);
                    } catch (const std::exception& e) {
                        std::cout << "Exception in socket_handler: " << e.what() << "\n";
                    };

                    co_return;

                }, boost::asio::detached);
            }
        }

    } catch (const std::exception& e) {

        std::cout << "Error accepting - " << e.what() << "\n";

        if (!l_acceptor.is_open()) open_acceptor();

    }

}



boost::asio::awaitable<void> low_network::socket_handler(std::shared_ptr<boost::asio::ip::tcp::socket> socket) {

    boost::beast::tcp_stream stream(std::move(*socket));

    boost::beast::flat_buffer buffer;

    try {

        for (;;) {

            boost::beast::http::request<boost::beast::http::string_body> req;
            boost::beast::http::response<boost::beast::http::string_body> res;

            co_await boost::beast::http::async_read(
                stream, buffer, req, boost::asio::use_awaitable);

            if (req.target() == "/demon_host_persist" && boost::beast::websocket::is_upgrade(req)) {
                std::cout << "[WS] WebSocket upgrade request received\n";

                // Transfer ownership of the socket to the WebSocket session
                boost::asio::co_spawn(
                    ioc,
                    [s = std::make_shared<ws::websocket_session>(stream.release_socket()), 
                     req = std::move(req)]() mutable -> boost::asio::awaitable<void> {
                        co_await s->run(std::move(req));
                    },
                    boost::asio::detached);

                co_return; // stop the HTTP loop
            };

            co_await http_route.handler(req,res);

            co_await boost::beast::http::async_write(
                stream, res, boost::asio::use_awaitable);

            if (res.need_eof()) {
                boost::beast::error_code ec;
                stream.socket().shutdown(boost::asio::ip::tcp::socket::shutdown_send, ec);
                break;
            };

            break;
        }
    } catch (const std::exception& e) {

        // std::cout << "Client Forcebly closed Connection : " << e.what() << std::endl;
        cout<<"CLient Forcibly Closed Connection "<<"\n";

    };

    co_return;
}