#include <gtest/gtest.h>
#include "Roles.h"

namespace ccd {
namespace {
using Pads=std::array<Sound,128>;
void put(Pads& pads,int n,String name,String category){
    pads[n].name=name;pads[n].category=category;
}
TEST(Roles,MapBoundariesAndCustom){
    RoleConfig c;
    for(int i=0;i<128;i++)EXPECT_EQ(mappedRole(c,i),i>=35&&i<=81?i:-1);
    c.map=1;
    for(int i=0;i<128;i++){
        EXPECT_EQ(mappedRole(c,i),i>=27&&i<=87?i:-1);
        if(i>=27&&i<=92)EXPECT_TRUE(roleName(i).isNotEmpty());
    }
    c.map=2;EXPECT_EQ(mappedRole(c,36),36);EXPECT_EQ(mappedRole(c,37),38);
    EXPECT_EQ(mappedRole(c,38),42);EXPECT_EQ(mappedRole(c,52),-1);
    c.map=3;c.custom[0]=92;c.custom[127]=89;c.custom[70]=999;
    EXPECT_EQ(mappedRole(c,0),92);EXPECT_EQ(mappedRole(c,127),89);
    EXPECT_EQ(mappedRole(c,70),-1);EXPECT_EQ(mappedRole(c,-1),-1);EXPECT_EQ(mappedRole(c,128),-1);
    std::array<int,128> hits{};hits[36]=hits[38]=4;hits[42]=8;
    EXPECT_EQ(detectRoleMap(hits),0);hits[82]=1;EXPECT_EQ(detectRoleMap(hits),1);
    hits[82]=hits[42]=0;hits[37]=2;EXPECT_EQ(detectRoleMap(hits),2);
}
TEST(Roles,FallbackPrecedenceAndCycles){
    RoleConfig c;Pads p;
    put(p,12,"Snare","Snare");put(p,38,"Kick","Kick");put(p,50,"Bass","Bass");
    auto t=buildRoles(c,p);
    EXPECT_EQ(t.notes[37].pad,12);EXPECT_FLOAT_EQ(t.notes[37].gain,.45f);
    EXPECT_EQ(t.notes[40].pad,12);EXPECT_EQ(t.notes[39].used,38);
    EXPECT_EQ(t.notes[36].pad,38);EXPECT_EQ(t.notes[38].pad,12);EXPECT_EQ(t.roles[92].pad,50);
    EXPECT_TRUE(roleWarning(t.notes[40]).isNotEmpty());
    EXPECT_TRUE(roleWarning(t.notes[38]).isEmpty());EXPECT_EQ(t.notes[20].pad,-1);
    put(p,77,"Snap","Snap");put(p,78,"Rim","Rim");
    t=buildRoles(c,p);
    EXPECT_EQ(t.notes[37].pad,78);EXPECT_EQ(t.notes[39].pad,77);EXPECT_EQ(t.notes[37].gain,1);
    c.fallback[40]=49;c.fallback[49]=40;
    t=buildRoles(c,p);EXPECT_EQ(t.notes[40].pad,-1);
    EXPECT_TRUE(roleWarning(t.notes[40]).isNotEmpty());
    c.slots[49]=12;EXPECT_EQ(buildRoles(c,p).notes[40].pad,12);
    c.slots[49]=999;c.fallback[49]=-9;EXPECT_EQ(buildRoles(c,p).notes[40].pad,-1);
}
TEST(Roles,TomPitchAndNearestSource){
    RoleConfig c;Pads p;
    put(p,13,"Tom Lo","LowTom");put(p,16,"Tom Hi","HighTom");c.tomStep=3;
    auto t=buildRoles(c,p);
    EXPECT_EQ(t.notes[41].pad,13);EXPECT_EQ(t.notes[41].semitones,-6);
    EXPECT_EQ(t.notes[47].pad,13);EXPECT_EQ(t.notes[47].semitones,3);
    EXPECT_EQ(t.notes[48].pad,16);EXPECT_EQ(t.notes[48].semitones,-3);
    c.pitchToms=false;EXPECT_EQ(buildRoles(c,p).notes[48].pad,-1);
    c.fallback[48]=45;EXPECT_EQ(buildRoles(c,p).notes[48].pad,13);
}
TEST(Roles,CymbalsAndChokeByArticulation){
    RoleConfig c;Pads p;
    put(p,1,"HH Cl","ClosedHat");put(p,2,"HH Op","OpenHat");put(p,3,"Crash","Cymbal");put(p,4,"Ride","Cymbal");
    put(p,5,"Mute Hi Conga","Conga");put(p,6,"Open Hi Conga","Conga");
    put(p,7,"Mute Cuica","Perc");put(p,8,"Open Cuica","Perc");
    put(p,9,"Mute Triangle","Perc");put(p,10,"Open Triangle","Perc");
    auto t=buildRoles(c,p);
    for(int n:{52,55,57})EXPECT_EQ(t.notes[n].pad,3);
    EXPECT_EQ(t.notes[53].pad,4);EXPECT_EQ(t.notes[44].pad,1);
    EXPECT_EQ(t.notes[44].choke,t.notes[42].choke);
    for(int n:{42,62,78,80}){
        auto a=t.notes[n],b=t.notes[n==42?46:n+1];
        EXPECT_GT(a.choke,127);EXPECT_EQ(a.choke,b.choke);
        EXPECT_NE(a.pad,b.pad);EXPECT_GE(a.pad,0);EXPECT_GE(b.pad,0);
    }
    EXPECT_NE(t.notes[42].choke,t.notes[62].choke);EXPECT_NE(t.notes[78].choke,t.notes[80].choke);
}
}
}
