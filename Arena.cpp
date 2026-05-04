#include "Arena.h"
#include <iostream>
#include <chrono>
#include <thread>
#include <filesystem>
#include <dlfcn.h>
#include <cstdlib>
#include <ctime>
#include <algorithm>

namespace fs = std::filesystem;

Arena::Arena(const ArenaConfig& config) : m_config(config), m_current_round(0) {
    // Initialize the board based on the provided configuration
    m_board.resize(m_config.height, std::vector<char>(m_config.width, '.'));
    
    std::srand(static_cast<unsigned int>(std::time(nullptr)));
}

Arena::~Arena() {
    // Clean up dynamic libraries and instantiated robots
    for (auto& r_state : m_robots) {
        if (r_state.robot) delete r_state.robot;
        if (r_state.dl_handle) dlclose(r_state.dl_handle);
    }
}

void Arena::run() {
    // Step 1: Handled in constructor
    // Step 2 & 3: Initialization
    place_obstacles();
    load_robots();
    place_robots();

    while (m_current_round <= m_config.max_rounds) {
        m_current_round++;

        std::cout << "\n========= starting round " << m_current_round << " =========\n";
        print_board();

        // Step 4: Loop through each robot
        for (auto& r_state : m_robots) {
            
            // 4.3: Check for winner
            if (count_alive_robots() <= 1) {
                std::cout << "\nGame Over! We have a winner.\n";
                return;
            }

            // 4.4: Check to see if this current robot is dead
            if (r_state.robot->get_health() <= 0) {
                r_state.is_dead = true;
                continue; 
            }
            
            int current_r, current_c;
            r_state.robot->get_current_location(current_r, current_c);
            std::cout << "\n" << r_state.robot->m_name << " " << r_state.symbol 
                      << " (" << current_r << "," << current_c << ") Health: " << r_state.robot->get_health()
                      << " Armor: " << r_state.robot->get_armor() << "\n";

            // 4.5: get radar direction
            int radar_dir = 0;
            r_state.robot->get_radar_direction(radar_dir);

            // 4.6: Scan arena and produce RadarObj vector
            std::vector<RadarObj> radar_results;
            perform_radar_scan(r_state, radar_dir, radar_results);
            
            std::cout << "  radar scan returned ";
            if (radar_results.empty()) std::cout << "nothing\n";
            else {
                for (size_t i = 0; i < radar_results.size(); ++i) {
                    std::cout << radar_results[i].m_type << " at " << radar_results[i].m_row << "," << radar_results[i].m_col;
                    if (i < radar_results.size() - 1) std::cout << " and ";
                }
                std::cout << "\n";
            }

            // 4.7: Pass radar results to the robot
            r_state.robot->process_radar_results(radar_results);

            // 4.8: Get shot location
            int shot_r = 0, shot_c = 0;
            if (r_state.robot->get_shot_location(shot_r, shot_c)) {
                // 4.9: Handled Shot
                handle_shot(r_state, shot_r, shot_c);
            } else {
                std::cout << "  not firing\n";
                // 4.10: Handle Move (Only if no shot was taken)
                int move_dir = 0, move_dist = 0;
                r_state.robot->get_move_direction(move_dir, move_dist);
                if (move_dir != 0 && move_dist != 0) {
                    handle_movement(r_state, move_dir, move_dist);
                    int new_r, new_c;
                    r_state.robot->get_current_location(new_r, new_c);
                    std::cout << "  moving to (" << new_r << "," << new_c << ")\n";
                }
            }

            // 4.11 & 4.12: Sleep if watching live
            if (m_config.game_state_live) {
                std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<int>(m_config.sleep_interval * 1000)));
            }
        }
    }
}

void Arena::load_robots() {
    // Prioritize the 'robots' subdirectory, fallback to current directory
    std::string target_dir = "robots";
    if (!fs::exists(target_dir) || !fs::is_directory(target_dir)) {
        target_dir = ".";
    }

    std::string symbols = "@#$%&!*+?";
    int symbol_idx = 0;

    for (const auto& entry : fs::directory_iterator(target_dir)) {
        std::string filename = entry.path().filename().string();
        
        if (entry.path().extension() == ".cpp" && filename.find("Robot_") == 0) {
            std::string full_path = entry.path().string();
            std::string so_name = "./" + entry.path().stem().string() + ".so";

            // Compile to .so file
            std::string compile_cmd = "g++ -shared -fPIC -o " + so_name + " " + full_path + " RobotBase.o -I. -std=c++20";
            std::cout << "Compiling " << filename << "...\n";
            if (std::system(compile_cmd.c_str()) != 0) {
                std::cerr << "Failed to compile " << filename << "\n";
                continue;
            }

            // Load the dynamic library
            void* handle = dlopen(so_name.c_str(), RTLD_LAZY);
            if (!handle) {
                std::cerr << "Failed to load " << so_name << ": " << dlerror() << "\n";
                continue;
            }

            // Locate the factory function
            RobotFactory create_robot = (RobotFactory)dlsym(handle, "create_robot");
            if (!create_robot) {
                std::cerr << "Failed to find create_robot in " << so_name << "\n";
                dlclose(handle);
                continue;
            }

            // Instantiate the robot
            RobotBase* robot = create_robot();
            if (robot) {
                char sym = symbols[symbol_idx % symbols.length()];
                symbol_idx++;
                robot->m_character = sym;
                m_robots.push_back({robot, handle, sym, false});
                std::cout << "Loaded " << robot->m_name << " (" << sym << ")\n";
            } else {
                dlclose(handle);
            }
        }
    }
}

void Arena::place_obstacles() {
    auto place_random = [&](int count, char type) {
        int placed = 0;
        while (placed < count) {
            int r = std::rand() % m_config.height;
            int c = std::rand() % m_config.width;
            if (m_board[r][c] == '.') {
                m_board[r][c] = type;
                placed++;
            }
        }
    };

    place_random(m_config.mounds, 'M');
    place_random(m_config.pits, 'P');
    place_random(m_config.flamethrowers, 'F');
}

void Arena::place_robots() {
    for (auto& r_state : m_robots) {
        r_state.robot->set_boundaries(m_config.height, m_config.width);
        bool placed = false;
        
        while (!placed) {
            int r = std::rand() % m_config.height;
            int c = std::rand() % m_config.width;
            
            // Verify it's an empty floor space with no other robot there
            if (m_board[r][c] == '.') {
                // We can safely move it here. (Robots start at 0,0 by default before this)
                // Movement collision checks for other robots can just check get_current_location.
                r_state.robot->move_to(r, c);
                placed = true;
            }
        }
    }
}

void Arena::perform_radar_scan(const RobotState& r_state, int direction, std::vector<RadarObj>& out_results) {
    int start_r, start_c;
    r_state.robot->get_current_location(start_r, start_c);

    auto check_and_add = [&](int r, int c) {
        if (r < 0 || r >= m_config.height || c < 0 || c >= m_config.width) return;
        if (r == start_r && c == start_c) return; // Don't include the robot itself

        char type = '\0';
        for (const auto& rs : m_robots) {
            int rr, rc;
            rs.robot->get_current_location(rr, rc);
            if (rr == r && rc == c) {
                type = rs.is_dead ? 'X' : 'R';
                break;
            }
        }
        if (type == '\0' && m_board[r][c] != '.') {
            type = m_board[r][c];
        }
        if (type != '\0') {
            out_results.emplace_back(type, r, c);
        }
    };

    if (direction == 0) {
        // 0: read the 8 squares immediately surrounding the robot
        for (int dr = -1; dr <= 1; ++dr) {
            for (int dc = -1; dc <= 1; ++dc) {
                if (dr == 0 && dc == 0) continue;
                check_and_add(start_r + dr, start_c + dc);
            }
        }
    } else if (direction >= 1 && direction <= 8) {
        // Find the perpendicular directions to make the ray 3 cells wide
        auto mod8 = [](int x) { return ((x - 1 + 8) % 8) + 1; };
        int p1 = mod8(direction + 2);
        int p2 = mod8(direction - 2);

        int dr = directions[direction].first, dc = directions[direction].second;
        int p1_dr = directions[p1].first, p1_dc = directions[p1].second;
        int p2_dr = directions[p2].first, p2_dc = directions[p2].second;

        int curr_r = start_r + dr;
        int curr_c = start_c + dc;

        // Iterate in a direct line to the edge of the arena
        while (curr_r >= 0 && curr_r < m_config.height && curr_c >= 0 && curr_c < m_config.width) {
            check_and_add(curr_r, curr_c);
            check_and_add(curr_r + p1_dr, curr_c + p1_dc);
            check_and_add(curr_r + p2_dr, curr_c + p2_dc);

            curr_r += dr;
            curr_c += dc;
        }
    }
}

void Arena::handle_shot(RobotState& shooter, int target_row, int target_col) {
    int sr, sc;
    shooter.robot->get_current_location(sr, sc);

    // Calculate the normalized direction vector of the shot
    int dr = (target_row > sr) ? 1 : (target_row < sr) ? -1 : 0;
    int dc = (target_col > sc) ? 1 : (target_col < sc) ? -1 : 0;

    WeaponType weapon = shooter.robot->get_weapon();
    std::cout << "  firing " << weapon << " at " << target_row << "," << target_col << "\n";

    // Helper lambda to apply localized damage if a robot exists at that cell
    auto apply_hit = [&](int r, int c, int min_dmg, int max_dmg) {
        if (r < 0 || r >= m_config.height || c < 0 || c >= m_config.width) return;
        for (auto& rs : m_robots) {
            if (rs.is_dead) continue;
            int rr, rc;
            rs.robot->get_current_location(rr, rc);
            if (rr == r && rc == c) {
                std::cout << "  Hits Robot " << rs.robot->m_name << " at " << r << "," << c << "\n";
                int dmg = min_dmg + (std::rand() % (max_dmg - min_dmg + 1));
                int armor = rs.robot->get_armor();
                int reduced_dmg = dmg - (dmg * (armor * 10) / 100);
                
                rs.robot->take_damage(reduced_dmg);
                rs.robot->reduce_armor(1);
                std::cout << "  " << rs.robot->m_name << " takes " << reduced_dmg << " damage\n";
                
                if (rs.robot->get_health() <= 0) {
                    rs.is_dead = true;
                    std::cout << "  " << rs.robot->m_name << " is destroyed!\n";
                }
            }
        }
    };

    if (weapon == railgun) {
        if (dr == 0 && dc == 0) return;
        int curr_r = sr + dr;
        int curr_c = sc + dc;
        // Railgun shoots through everything all the way to the edge of the board
        while (curr_r >= 0 && curr_r < m_config.height && curr_c >= 0 && curr_c < m_config.width) {
            apply_hit(curr_r, curr_c, 10, 20);
            curr_r += dr;
            curr_c += dc;
        }
    } 
    else if (weapon == grenade) {
        if (shooter.robot->get_grenades() > 0) {
            shooter.robot->decrement_grenades();
            // Damages a 3x3 box at the target point regardless of path or distance
            for (int r = target_row - 1; r <= target_row + 1; ++r) {
                for (int c = target_col - 1; c <= target_col + 1; ++c) {
                    apply_hit(r, c, 10, 40);
                }
            }
        } else {
            std::cout << "  Out of grenades!\n";
        }
    } 
    else if (weapon == hammer) {
        // Requires adjacent proximity (dist <= 1)
        if (std::abs(target_row - sr) <= 1 && std::abs(target_col - sc) <= 1 && !(target_row == sr && target_col == sc)) {
            apply_hit(target_row, target_col, 50, 60);
        }
    } 
    else if (weapon == flamethrower) {
        if (dr == 0 && dc == 0) return;
        
        // Extract direction axis 1 through 8 to find the two perpendicular axes for the 3-wide footprint
        int dir_idx = 0;
        for (int i = 1; i <= 8; ++i) {
            if (directions[i].first == dr && directions[i].second == dc) {
                dir_idx = i;
                break;
            }
        }
        
        auto mod8 = [](int x) { return ((x - 1 + 8) % 8) + 1; };
        int p1_dr = directions[mod8(dir_idx + 2)].first, p1_dc = directions[mod8(dir_idx + 2)].second;
        int p2_dr = directions[mod8(dir_idx - 2)].first, p2_dc = directions[mod8(dir_idx - 2)].second;

        // Shoots 4 cells forward and 3 cells wide
        for (int step = 1; step <= 4; ++step) {
            int curr_r = sr + dr * step;
            int curr_c = sc + dc * step;
            
            apply_hit(curr_r, curr_c, 30, 50); // Center flame
            apply_hit(curr_r + p1_dr, curr_c + p1_dc, 30, 50); // Right side
            apply_hit(curr_r + p2_dr, curr_c + p2_dc, 30, 50); // Left side
        }
    }
}

void Arena::handle_movement(RobotState& mover, int direction, int distance) {
    if (mover.is_dead || direction < 1 || direction > 8) return;

    int speed = mover.robot->get_move_speed();
    if (speed <= 0) return; // Cannot move if speed is 0 (e.g. trapped in pit)

    int max_dist = std::min(distance, speed);
    int dr = directions[direction].first;
    int dc = directions[direction].second;

    for (int step = 1; step <= max_dist; ++step) {
        int curr_r, curr_c;
        mover.robot->get_current_location(curr_r, curr_c);
        int nr = curr_r + dr;
        int nc = curr_c + dc;

        // Check boundary limits
        if (nr < 0 || nr >= m_config.height || nc < 0 || nc >= m_config.width) {
            break; // Stop at the edge
        }

        // Check if there is a robot (Dead 'X' or Alive 'R') at the target cell
        bool hit_robot = false;
        for (const auto& rs : m_robots) {
            int rr, rc;
            rs.robot->get_current_location(rr, rc);
            if (rr == nr && rc == nc) {
                hit_robot = true;
                break;
            }
        }
        if (hit_robot) {
            break; // Robots act like mounds and block movement
        }

        char cell_type = m_board[nr][nc];

        if (cell_type == 'M') {
            break; // Mound stops movement completely
        } 
        else if (cell_type == 'P') {
            mover.robot->move_to(nr, nc);
            mover.robot->disable_movement(); // Trapped in the pit
            break;
        } 
        else if (cell_type == 'F') {
            mover.robot->move_to(nr, nc);
            
            // Take flamethrower damage (30 - 50)
            int dmg = 30 + (std::rand() % 21);
            int armor = mover.robot->get_armor();
            int reduced_dmg = dmg - (dmg * (armor * 10) / 100);
            
            mover.robot->take_damage(reduced_dmg);
            mover.robot->reduce_armor(1);
            
            if (mover.robot->get_health() <= 0) {
                mover.is_dead = true;
                m_board[nr][nc] = '.'; // Flamethrower is gone if robot dies on it
                break;
            }
        } 
        else {
            // Empty floor '.'
            mover.robot->move_to(nr, nc);
        }
    }
}

void Arena::print_board() {
    // Print column headers
    std::cout << "   ";
    for (int c = 0; c < m_config.width; ++c) {
        if (c < 10) std::cout << "  " << c;
        else std::cout << " " << c;
    }
    std::cout << "\n";

    for (int r = 0; r < m_config.height; ++r) {
        // Print row header
        if (r < 10) std::cout << " " << r << " ";
        else std::cout << r << " ";

        for (int c = 0; c < m_config.width; ++c) {
            bool found_robot = false;
            for (const auto& r_state : m_robots) {
                int rr, rc;
                r_state.robot->get_current_location(rr, rc);
                if (rr == r && rc == c) {
                    std::cout << (r_state.is_dead ? " X" : " R") << r_state.symbol;
                    found_robot = true;
                    break;
                }
            }
            if (!found_robot) std::cout << "  " << m_board[r][c];
        }
        std::cout << "\n";
    }
}

int Arena::count_alive_robots() {
    int count = 0;
    for(const auto& r : m_robots) { if (!r.is_dead) count++; }
    return count;
}