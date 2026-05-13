#pragma once

#include <iostream>
#include <string>
#include <memory>
#include <functional>

#include <boost/asio.hpp>
#include <boost/beast.hpp>

using namespace std;

class high_network{
    public:
    high_network()=default;
    boost::asio::awaitable<void> handler(boost::beast::http::request<boost::beast::http::string_body>& req,boost::beast::http::response<boost::beast::http::string_body>& res);

    private:
    void notFound(boost::beast::http::response<boost::beast::http::string_body>& res);
};



void high_network::notFound(boost::beast::http::response<boost::beast::http::string_body>& res){
    try{

        res.result(boost::beast::http::status::not_found);
        res.body() = R"({"status":"failed","Searched Resource not Found"})";

    } catch(std::exception& error){
        cout<<"Internal Server Error"<<endl;
        res.result(boost::beast::http::status::internal_server_error);
        res.body() = R"({"status":"failed","Internal Server Error"})";
    };
};


boost::asio::awaitable<void> high_network::handler(boost::beast::http::request<boost::beast::http::string_body>& req,boost::beast::http::response<boost::beast::http::string_body>& res){
    try{

        res.version(req.version());
    
        res.set(boost::beast::http::field::server, "Demon Relay Server");

        res.set(boost::beast::http::field::content_type, "application/json");

        

        res.keep_alive(req.keep_alive());

        res.prepare_payload();

    } catch(std::exception& error){
        cout<<"Internal Server Error Relaying - "<<error.what()<<endl;
        res.result(boost::beast::http::status::not_found);
        res.body() = R"({"status":"failed","message":"Relay Error"})";
        res.prepare_payload();
    };
    co_return;
};