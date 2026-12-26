#pragma once
#include "Model.h"

namespace ccd {
// The integer identifiers persist independently of translations and source maps.
// 27..87 coincide with GM2. Extra kit roles occupy 88..92.
struct RoleConfig {
    bool enabled=true, pitchToms=true;
    int map=0; // 0 GM, 1 GM2, 2 C1 rack, 3 custom
    float tomStep=2;
    std::array<int,128> custom, slots, fallback;
    RoleConfig();
    bool operator==(const RoleConfig&) const=default;
};
struct RoleRoute {
    int pad=-1,role=-1,used=-1,choke=0;
    float gain=1,semitones=0;
};
struct RoleTable {
    std::array<RoleRoute,128> notes,roles;
};
// Always compute the role view. Direct bypasses this table on the audio thread.
RoleTable resolveRoles(const RoleConfig&,const std::array<int,128>&);
RoleTable buildRoles(const RoleConfig&,const std::array<Sound,128>&);
String roleName(int role);
String roleWarning(const RoleRoute&);
int mappedRole(const RoleConfig&,int note);
int detectRoleMap(const std::array<int,128>& hits);
int inferRole(const Sound&);
}
