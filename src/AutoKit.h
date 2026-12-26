#pragma once
#include "Roles.h"
namespace ccd {
struct AutoKit {
    // Includes every variation. Each family contributes only one vote to the medoid.
    std::array<std::vector<int>,128> candidates;
};
struct LayerGroup {
    int mode=0; // 1 round-robin, 3 velocity
    std::vector<int> members;
};
int candidateRole(const AutoKit&,const RoleConfig&,int role);
AutoKit buildAutoKit(const std::vector<Sound>&);
std::vector<int> similarSounds(const std::vector<Sound>&,const std::vector<int>&,int current);
int classifyRole(const Sound&);
LayerGroup soundLayers(const std::vector<Sound>&,const std::vector<int>& candidates,int current);
}
