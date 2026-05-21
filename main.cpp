#include <iostream>
#include <string>
#include <io_context.h>
#include <env.h>
#include <global.h>
#include <utility_module.h>
#include <low_network.h>


using namespace std;

int main(){

    Env::loadEnvFile(ENV_PATH);

    bool isLoaded = utility::config::generate_rsa_keypair(Env::get("PRIVATE_PEM"),Env::get("PUBLIC_PEM"));
    if(!isLoaded) std::exit(1);

    auto& io_context = core::IoContext::main();

    boost::asio::signal_set signals(io_context, SIGINT, SIGTERM);
    signals.async_wait([&](auto, auto) {
        io_context.stop();
    });

    domain_dtl connection_obj = {Env::get("RELAY_DOMAIN"),Env::get("RELAY_PORT","8080")};

    io_context.run();

    return 0;
}