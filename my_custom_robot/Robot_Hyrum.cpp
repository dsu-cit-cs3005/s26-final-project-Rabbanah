#include "RobotBase.h"
#include <vector>
#include <cstdlib>

class Robot_Hyrum : public RobotBase 
{
private:
    int target_row = -1;
    int target_col = -1;
    int radar_dir = 1;

public:
    // Initialize with 3 movement, 4 armor, and the grenade launcher
    Robot_Hyrum() : RobotBase(3, 4, grenade) 
    {
        m_name = "Hyrum";
    }

    // Sweep the radar in a 360-degree circle
    virtual void get_radar_direction(int& radar_direction) override 
    {
        radar_direction = radar_dir;
        radar_dir++;
        if (radar_dir > 8) {
            radar_dir = 1;
        }
    }

    // Process radar results to find the first live enemy
    virtual void process_radar_results(const std::vector<RadarObj>& radar_results) override 
    {
        target_row = -1;
        target_col = -1;
        for (const auto& obj : radar_results) 
        {
            if (obj.m_type == 'R') // Found an enemy
            {
                target_row = obj.m_row;
                target_col = obj.m_col;
                break; // Target acquired, stop looking
            }
        }
    }

    // If we have a target and grenades left, fire!
    virtual bool get_shot_location(int& shot_row, int& shot_col) override 
    {
        if (target_row != -1 && target_col != -1 && get_grenades() > 0) 
        {
            shot_row = target_row;
            shot_col = target_col;
            
            // Clear target after shooting
            target_row = -1;
            target_col = -1;
            return true;
        }
        return false;
    }

    // Move towards the top-left corner (0,0) if not already there
    virtual void get_move_direction(int& move_direction, int& move_distance) override 
    {
        int r, c;
        get_current_location(r, c);
        move_distance = 1; // Move carefully, one step at a time

        if (r > 0 && c > 0) move_direction = 8; // Move Up-Left
        else if (r > 0)     move_direction = 1; // Move Up
        else if (c > 0)     move_direction = 7; // Move Left
        else {
            move_direction = 0; // We are in the corner, bunker down!
            move_distance = 0;
        }
    }
};

// Factory function to create Robot_Hyrum
extern "C" RobotBase* create_robot() 
{
    return new Robot_Hyrum();
}

// Required by grading arena/test harness: keep <= 50 chars.
extern "C" const char* robot_summary()
{
    return "Camps in the top-left corner and lobs grenades.";
}