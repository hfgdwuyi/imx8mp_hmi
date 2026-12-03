#pragma once
#include <string>

struct Patient {
    std::string name, sex, type, id, exam, protocol, weight, posture, time, room, status, indication;
    int age;
};

struct Pkg {
    std::string name, version, kind, size, status, file, desc, notes;
    bool active = false, installed = false, valid = false;
};

struct Alarm { std::string level, time, text; };
