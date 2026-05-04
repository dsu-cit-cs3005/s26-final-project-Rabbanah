#pragma once

#include <vector>
#include <string>
#include "RobotBase.h"
#include "RadarObj.h"

struct ArenaConfig {
    int height = 20;
    int width = 20;
    int max_rounds = 10000;
    double sleep_interval = 0.5;
    bool game_state_live = true;
    int flamethrowers = 5;
    int pits = 5;
    int mounds = 5;
};

// Wrapper to track the loaded robot alongside its dynamic library handle and arena status
struct RobotState {
    RobotBase* robot = nullptr;
    void* dl_handle = nullptr;
    char symbol = '?';
    bool is_dead = false;
};

class Arena {
public:
    Arena(const ArenaConfig& config);
    ~Arena();

    // Main loop mapping to the specification requirements
    void run();

private:
    ArenaConfig m_config;
    std::vector<std::vector<char>> m_board;
    std::vector<RobotState> m_robots;
    int m_current_round;

    // Initialization routines
    void load_robots();
    void place_obstacles();
    void place_robots();

    // Game mechanics (To be implemented)
    void perform_radar_scan(const RobotState& r_state, int direction, std::vector<RadarObj>& out_results);
    void handle_shot(RobotState& shooter, int target_row, int target_col);
    void handle_movement(RobotState& mover, int direction, int distance);

    // Utility routines
    void print_board();
    int count_alive_robots();
};