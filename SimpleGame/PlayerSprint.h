#pragma once

struct PlayerSprint
{
    bool Ready(float stamina)
    {
        if (stamina <= 2.f)
        {
            recovering = true;
        }
        else if (stamina >= 20.f)
        {
            recovering = false;
        }
        return !recovering;
    }

private:
    bool recovering = false;
};
