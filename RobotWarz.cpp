#include <iostream>
#include <fstream>
#include <string>
#include <sstream>
#include "Arena.h"

ArenaConfig parse_config(const std::string& filename) {
    ArenaConfig cfg;
    std::ifstream file(filename);
    
    if (!file.is_open()) {
        std::cerr << "Warning: Could not open config file: " << filename << ". Using defaults.\n";
        return cfg;
    }
    
    std::string line;
    while (std::getline(file, line)) {
        std::istringstream iss(line);
        std::string key;
        if (std::getline(iss, key, ':')) {
            // Basic parsing layout - expand based on robust requirements
            if (key == "Arena_Size") {
                iss >> cfg.height >> cfg.width;
            } else if (key == "Max_Rounds") {
                iss >> cfg.max_rounds;
            } else if (key == "Sleep_interval") {
                iss >> cfg.sleep_interval;
            } else if (key == "Game_State_Live") {
                std::string val; iss >> val;
                cfg.game_state_live = (val == "true");
            } else if (key == "Flamethrowers") {
                iss >> cfg.flamethrowers;
            } else if (key == "Pits") {
                iss >> cfg.pits;
            } else if (key == "Mounds") {
                iss >> cfg.mounds;
            }
        }
    }
    return cfg;
}

int main(int argc, char* argv[]) {
    ArenaConfig config;
    if (argc >= 2) {
        config = parse_config(argv[1]);
    }

    Arena arena(config);
    arena.run();
    return 0;
}