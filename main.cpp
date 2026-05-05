#include <iostream>
#include <string>
#include <io_context.h>
#include <env.h>

using namespace std;

int main(){

    Env::loadEnvFile(ENV_PATH);

    auto& io_context = core::IoContext::main();

    boost::asio::signal_set signals(io_context, SIGINT, SIGTERM);
    signals.async_wait([&](auto, auto) {
        io_context.stop();
    });

    cout<<"Hello my world is Fucked up"<<"\n";

    io_context.run();

    return 0;
}