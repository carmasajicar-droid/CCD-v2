#pragma once
#include "Roles.h"
namespace ccd {
inline var saveRoles(const RoleConfig& c,bool machine=false){
 var v=new DynamicObject;
 auto put=[&](Identifier k,var x){v.getDynamicObject()->setProperty(k,x);};
 auto list=[](const auto& a){Array<var> values;for(auto i:a)values.add(i);return var(values);};
 put("schema",1);put("pitchToms",c.pitchToms);put("tomStep",c.tomStep);put("fallback",list(c.fallback));
 if(!machine){
   put("enabled",c.enabled);put("map",c.map);put("custom",list(c.custom));put("slots",list(c.slots));
 }
 return v;
}
inline RoleConfig readRoles(const var& v){
 RoleConfig c;
 if((int)v["schema"]!=1)return c;
 auto list=[](const var& x,auto& a){
   if(auto* values=x.getArray())for(int i=0;i<jmin(128,values->size());++i){
     auto& n=values->getReference(i);
     if((n.isInt()||n.isInt64())&&(int64)n>=-1&&(int64)n<=127)a[i]=(int)n;
   }
 };
 c.enabled=v.getProperty("enabled",true);c.map=jlimit(0,3,(int)v["map"]);
 c.pitchToms=v.getProperty("pitchToms",true);
 float step=v.getProperty("tomStep",2.0);if(std::isfinite(step))c.tomStep=jlimit(0.f,12.f,step);
 list(v["custom"],c.custom);list(v["slots"],c.slots);list(v["fallback"],c.fallback);
 return c;
}
}
