#include "Library.h"
#include <gtest/gtest.h>

namespace ccd {
TEST(Names, FamilyAndVerbatimModel){
    EXPECT_EQ(parse("Access Virus - TI").family,parse("Access Virus - B").family);
    EXPECT_EQ(parse("Roland TR808 hifi set").family,parse("Roland TR-909").family);
    EXPECT_EQ(parse("Akai MPC5000").family,parse("Akai MPC500").family);
    EXPECT_EQ(parse("Acetone Rhythm-Ace-FR-7L").family,parse("Acetone Rhythm-Ace").family);
    EXPECT_EQ(parse("Boss DR-Pad DRP-II").family,"DR-Pad");
    EXPECT_EQ(parse(String::fromUTF8("DrBöhm Böhmat-S")).make,String::fromUTF8("DrBöhm"));
    EXPECT_EQ(parse("Teenage-Engineering  PO-12").model," PO-12");
    EXPECT_EQ(parse("MultiMoog").make,"MultiMoog");
}
TEST(Names, RealFileStems){
    EXPECT_EQ(classify("EBassDrum_017"),"Kick");
    EXPECT_EQ(classify("Kick (12)"),"Kick");
    EXPECT_EQ(classify("Rimshot Snare 2"),"Rim");
    EXPECT_EQ(classify("TR909 Snr 3"),"Snare");
    EXPECT_EQ(classify("HH_pedal2"),"ClosedHat");
    EXPECT_EQ(classify("Hat_O03"),"OpenHat");
    EXPECT_EQ(classify("HiHatOp_127"),"OpenHat");
    EXPECT_EQ(classify("808TomLo"),"LowTom");
    EXPECT_EQ(classify("909_mTom"),"Tom");
    EXPECT_EQ(classify("Crashch3"),"Cymbal");
    EXPECT_EQ(classify("Cowb Elec"),"Cowbell");
    EXPECT_EQ(classify("Open Conga"),"Conga");
    EXPECT_EQ(classify("swoop"),"Other");
    EXPECT_EQ(classify("20080613022143_a#47f0000"),"Other");
    EXPECT_EQ(classify("Sample 0091"),"Other");
}
}
