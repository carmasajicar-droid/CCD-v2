#include <gtest/gtest.h>
#include "PresetShape.h"
#include <cmath>
#include <limits>
namespace ccd {
namespace {
using Notes=std::array<Sound,128>;
Expression coloured(){
    Expression e;e.outputDb=-2;e.curve=4;e.lowpass=.25f;e.tilt=-.375f;e.transient=.625f;
    e.human=true;e.cents=8;e.levelDb=1.5f;e.offsetMs=2.5f;
    e.hardware=true;e.bits=9;e.rateHz=18000;e.dacHz=6200;e.drive=.5f;e.wet=.75f;
    e.stageWet={0,.125f,.25f,.375f,.5f,.625f,.75f};
    return e;
}
TEST(PresetShape,FactoryBusIsolation){
    Settings a,b;
    a.rack.bus[0].parallel=true;a.rack.bus[0].filters[0].type=1;
    a.rack.bus[0].width=1.6f;a.rack.bus[0].gateMs=272;
    b.rack.master.trim=.4f;b.rack.bus[1].ping=.4f;
    auto v=captureShape(a,{});
    v.getDynamicObject()->setProperty("onlyBus",0);
    v.getDynamicObject()->setProperty("includeFilters",true);
    applyShape(b,{},v,2,false);EXPECT_EQ(b.rack.bus[0],Strip{});
    applyShape(b,{},v,4,false);
    EXPECT_EQ(b.rack.bus[0],a.rack.bus[0]);EXPECT_EQ(b.rack.master.trim,.4f);
    EXPECT_EQ(b.rack.bus[1].ping,.4f);
}
TEST(PresetShape,ExpressionJSONAndMigration){
    auto e=coloured();
    EXPECT_EQ(feelFromVar(JSON::parse(JSON::toString(feelToVar(e)))),e);
    EXPECT_EQ(feelFromVar(var()),Expression{});
    auto corrupt=feelFromVar(JSON::parse(R"({"human":"true","hardware":1,"curve":7,"tilt":-4,"cents":90,"bits":-1,"rateHz":0,"wet":5})"));
    EXPECT_FALSE(corrupt.human);EXPECT_FALSE(corrupt.hardware);
    EXPECT_EQ(corrupt.curve,4);EXPECT_EQ(corrupt.tilt,-1);EXPECT_EQ(corrupt.cents,30);
    EXPECT_EQ(corrupt.bits,4);EXPECT_EQ(corrupt.rateHz,2000);EXPECT_EQ(corrupt.wet,1);
    Notes src{},dst{};Settings a,b;
    src[35].category=src[36].category="Kick";dst[42].category="Kick";dst[43].category="Hat";
    a.pads[36].feel=e;
    auto shape=JSON::parse(JSON::toString(captureShape(a,src),true,10));
    applyShape(b,src,shape,29,true);
    EXPECT_EQ(b.pads[36].feel,Expression{});
    applyShape(b,src,shape,2,true);
    EXPECT_EQ(b.pads[35].feel,Expression{});EXPECT_EQ(b.pads[36].feel,e);
    applyShape(b,dst,shape,2,false);
    EXPECT_EQ(b.pads[42].feel,e);EXPECT_EQ(b.pads[43].feel,Expression{});
    b.pads[43].feel=e;
    applyShape(b,dst,JSON::parse(R"({"categories":{"Kick":{"tune":2}}})"),2,false);
    EXPECT_EQ(b.pads[42].feel,Expression{});EXPECT_EQ(b.pads[43].feel,e);
    applyShape(b,src,JSON::parse(R"({"pads":[{"note":36,"params":{"tune":-4}}]})"),2,true);
    EXPECT_EQ(b.pads[36].feel,Expression{});
    applyShape(b,dst,JSON::parse(R"({"default":{"feel":{"curve":2}},"categories":{"Kick":{"feel":{"tilt":0.5}}}})"),2,false);
    EXPECT_EQ(b.pads[42].feel.curve,2);EXPECT_EQ(b.pads[42].feel.tilt,.5f);
    EXPECT_EQ(b.pads[43].feel.curve,2);EXPECT_EQ(b.pads[43].feel.tilt,0);
}
TEST(PresetShape,ExpressionMorphAndOptIn){
    Notes notes{};notes[36].category="Kick";notes[37].category="Rim";
    Settings a,b,out;const auto e=coloured();b.pads[36].feel=e;
    morphShape(out,a,b,1,29);
    EXPECT_EQ(out.pads[36].feel,Expression{});
    morphShape(out,a,b,.5f,2);
    auto& x=out.pads[36].feel;
    EXPECT_TRUE(x.human);EXPECT_TRUE(x.hardware);EXPECT_EQ(x.wet,e.wet*.5f);
    for(int i=0;i<7;++i)EXPECT_EQ(x.stageWet[i],.5f*(1+e.stageWet[i]));
    EXPECT_EQ(x.cents,e.cents*.5f);EXPECT_EQ(x.levelDb,e.levelDb*.5f);
    EXPECT_EQ(x.tilt,e.tilt*.5f);EXPECT_EQ(x.rateHz,e.rateHz);
    morphShape(out,a,b,0,2);EXPECT_EQ(x,Expression{});
    morphShape(out,a,b,1,2);EXPECT_EQ(x,e);
    randomShape(out,notes,1,29);EXPECT_EQ(x,e);
    out.pads[37].feel=e;out.pads[37].feel.human=false;out.pads[37].feel.hardware=false;
    auto disabled=out.pads[37].feel;
    for(int k=0;k<64;++k)randomShape(out,notes,1,2);
    EXPECT_EQ(out.pads[37].feel,disabled);EXPECT_TRUE(x.human);EXPECT_TRUE(x.hardware);
    EXPECT_EQ(feelFromVar(feelToVar(x)),x);
    EXPECT_EQ(x.curve,e.curve);EXPECT_EQ(x.lowpass,e.lowpass);
}
TEST(PresetShape,ExactRoundTripAndScopeLocks){
    Notes notes{};
    notes[35].category=notes[36].category="Kick";
    Settings source,restored;
    source.pads[35].tune=-5;source.pads[36].tune=7;
    source.pads[35].output=14;source.pads[35].send=.3f;
    source.pads[35].mode=2;source.pads[35].bus=3;
    source.pads[35].fadeIn=25;source.pads[36].reverse=true;
    source.buses[3].solo=true;source.buses[3].send=.375f;
    source.rack.bus[5].filters[1]={3,2000,2};
    source.rack.pad[35].mods[4]={8,9,.5f,1.5f};
    source.rack.pad[36].fx[1]=.25f;source.rack.macros[5]=.5f;
    source.rack.returns[1].feedback=.625f;
    source.rack.master.order={5,4,0,1,2,6,3};
    auto shape=JSON::parse(JSON::toString(captureShape(source,notes),false,10));
    ASSERT_TRUE(shape.isObject());
    applyShape(restored,notes,shape,1,true);
    EXPECT_EQ(restored.pads[35].output,14);EXPECT_TRUE(restored.buses[3].solo);
    EXPECT_EQ(restored.pads[35].send,0);EXPECT_EQ(restored.pads[35].tune,0);
    applyShape(restored,notes,shape,2,true);
    EXPECT_EQ(restored.pads[35].tune,-5);EXPECT_EQ(restored.pads[36].tune,7);
    EXPECT_EQ(restored.pads[35].fadeIn,25);EXPECT_TRUE(restored.pads[36].reverse);
    EXPECT_EQ(restored.rack.bus[5].filters[1].type,3);
    EXPECT_EQ(restored.rack.pad[36].fx[1],0);
    applyShape(restored,notes,shape,4,true);
    EXPECT_FLOAT_EQ(restored.pads[35].send,.3f);
    EXPECT_EQ(restored.buses[3].send,.375f);
    EXPECT_EQ(restored.rack.pad[36].fx[1],.25f);
    EXPECT_EQ(restored.rack.pad[35].mods[4].source,0);
    applyShape(restored,notes,shape,8,true);
    EXPECT_TRUE(restored.rack==source.rack);
}
TEST(PresetShape,SingleCategoryAcrossMachinesAndAbsentCategory){
    Notes first{},second{};
    first[20].category="ClosedHat";
    second[17].category="Kick";second[21].category="OpenHat";second[123].category="Hat";
    Settings a,b;a.pads[20].tune=-3;a.rack.pad[20].fx[4]=.7f;
    b.pads[17].tune=6;b.rack.master.fx[2]=.4f;
    auto s=captureShape(a,first,20);
    applyShape(b,second,s,6,false);
    EXPECT_EQ(b.pads[17].tune,6);EXPECT_EQ(b.pads[21].tune,-3);EXPECT_EQ(b.pads[123].tune,-3);
    EXPECT_FLOAT_EQ(b.rack.pad[123].fx[4],.7f);EXPECT_FLOAT_EQ(b.rack.master.fx[2],.4f);
    b.pads[21].tune=1;second[21].category="Other";second[123].category="Snare";
    applyShape(b,second,s,6,false);
    EXPECT_EQ(b.pads[21].tune,1);EXPECT_EQ(b.rack.pad[17].fx[4],0);
}
TEST(PresetShape,GlobalFallbackAndMalformedInput){
    Notes notes{};notes[42].category="Kick";notes[43].category="FX";
    Settings out;
    auto doc=JSON::parse(R"({"default":{"tune":-4},"categories":{"Kick":{"tune":3,"end":-2,"start":99,"bus":70,"strip":{"fx":[-2,4],"order":[88,88]}}}})");
    applyShape(out,notes,doc,15,false);
    EXPECT_EQ(out.pads[42].tune,3);EXPECT_EQ(out.pads[43].tune,-4);
    EXPECT_GT(out.pads[42].end,out.pads[42].start);EXPECT_EQ(out.pads[42].bus,5);
    EXPECT_EQ(out.rack.pad[42].fx[0],0);EXPECT_EQ(out.rack.pad[42].fx[1],1);
    EXPECT_EQ(out.rack.pad[42].order,Strip{}.order);
    applyShape(out,notes,JSON::parse(R"({"pads":[{"note":-21},{"note":980},false]})"),15,true);
    EXPECT_EQ(out.pads[42].tune,3);
}
TEST(PresetShape,MorphEndpointsAndScopedVariation){
    Notes notes{};notes[28].category="Bass";
    Settings a,b,out;b.pads[28].tune=9;b.rack.pad[28].filters[0].hz=4000;
    b.rack.pad[28].mods[7]={3,4,.5f,2};b.rack.master.fx[3]=.75f;
    out.pads[28].gain=.125f;
    morphShape(out,a,b,.5f,2);
    EXPECT_EQ(out.pads[28].tune,4.5f);EXPECT_NEAR(out.rack.pad[28].filters[0].hz,2000.f,.002f);
    EXPECT_EQ(out.pads[28].gain,.125f);EXPECT_EQ(out.rack.master.fx[3],0);
    morphShape(out,a,b,1,15);EXPECT_TRUE(out.rack==b.rack);
    morphShape(out,a,b,0,15);EXPECT_TRUE(out.rack==a.rack);
    randomShape(out,notes,0,15);EXPECT_TRUE(out.rack==a.rack);
    randomShape(out,notes,std::numeric_limits<float>::quiet_NaN(),15);EXPECT_EQ(out.pads[28].tune,0);
    for(int k=0;k<100;k++)randomShape(out,notes,1,2);
    EXPECT_TRUE(out.rack==a.rack);EXPECT_LE(std::abs(out.pads[28].tune),12.f);
    EXPECT_GE(out.pads[28].end,.45f);EXPECT_EQ(out.pads[0].tune,0.f);
}
}
}
