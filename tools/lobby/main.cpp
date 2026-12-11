// SPDX-License-Identifier: GPL-3.0-only
#include "mqtt.h"
#include "online.h"
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>

int main(int argc, char *argv[]) {
    unsigned port = openkai2::mqtt::default_port;
    std::string roleFile="openkai2-roles.log";
    for (int i = 1; i < argc; ++i) {
        if (std::strncmp(argv[i], "--port=", 7) == 0)
            port = unsigned(std::strtoul(argv[i] + 7, nullptr, 10));
        else if (std::strncmp(argv[i],"--roles=",8)==0 && argv[i][8])
            roleFile=argv[i]+8;
        else {
            std::cout << "Usage: OpenKai2Lobby [--port=" << openkai2::mqtt::default_port << "] [--roles=FILE]\n"
                      << "Runs a small online service for OpenKai2 rooms, players and invites (an MQTT broker).\n";
            return argc == 2 && (std::strcmp(argv[1], "--help") == 0 || std::strcmp(argv[1], "-h") == 0) ? 0 : 2;
        }
    }
    if (port < 1 || port > 65535) {
        std::cerr << "Choose a port between 1 and 65535\n";
        return 2;
    }
    try {
        const std::atomic<bool> stopping{false};
        openkai2::mqtt::RetainedJournal roles;
        roles.topicPrefix=openkai2::online::role_topic_prefix;
        std::ifstream saved(roleFile,std::ios::binary);
        std::string line;
        while (std::getline(saved,line)) {
            const auto separator=line.find('\t');
            if (separator==std::string::npos || line.size()>256 || line.rfind(roles.topicPrefix,0)!=0) continue;
            const auto topic=line.substr(0,separator);
            const auto payload=line.substr(separator+1);
            const auto before=roles.initial.find(topic);
            if (before==roles.initial.end() && roles.initial.size()>=4000) continue;
            if (openkai2::online::allow_service_publish(topic,payload,before==roles.initial.end() ? std::string() : before->second))
                roles.initial[topic]=payload;
        }
        saved.close();
        std::ofstream check(roleFile,std::ios::binary|std::ios::app);
        if (!check) throw std::runtime_error("Could not open the role journal");
        check.close();
        roles.append=[roleFile](const std::string& topic,const std::string& payload) {
            // The leading newline keeps a later record separate after a partial write.
            std::ofstream out(roleFile,std::ios::binary|std::ios::app);
            out << '\n' << topic << '\t' << payload << '\n';
            out.flush();
            return bool(out);
        };
        openkai2::mqtt::serve(uint16_t(port),stopping,{},&openkai2::online::allow_service_publish,std::move(roles));
    } catch (const std::exception &error) {
        std::cerr << "[lobby] " << error.what() << '\n';
        return 1;
    }
    return 0;
}
