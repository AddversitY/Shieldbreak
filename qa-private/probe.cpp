// Independent capture driver. Only UE API shims (ue_stub.h) are shared with Engine's replay.
#include "ue_stub.h"
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include "production.inc"
struct AShieldbreakArena {
 FShieldbreakMapLayout Layout; FName MapId; ENetMode Mode = NM_Standalone;
 std::vector<std::unique_ptr<UInstancedStaticMeshComponent>> Owned;
 std::vector<UInstancedStaticMeshComponent*> Registered;
 int Attempts = 0, Walls = -1, Floors = -1; bool Season = false, Pack = false;
 ENetMode GetNetMode() const { return Mode; }
 template<typename T> T* AddDecoration(const TCHAR* tag, UStaticMesh* mesh) {
  Owned.push_back(std::make_unique<T>()); auto* c=Owned.back().get();
  c->BaseName=tag; c->Mesh=mesh; c->SetCollisionEnabled(ECollisionEnabled::NoCollision); return c;
 }
 void AddInstanceComponent(UInstancedStaticMeshComponent* c) { Registered.push_back(c); }
 void ApplyKitSurfaces(UMeshComponent* c, const FShieldbreakMapLook&, float = 0) const { ++c->SurfaceCalls; }
 bool BuildKeelPackKit(); void BuildCladding();
};
#include "paths.inc"

static bool has(const std::string& s,const char* t) { return s.find(t)!=std::string::npos; }
static void run(const std::string& id, std::string map, const std::string& assets, const std::string& edit,
                const std::vector<std::string>& flags, bool optIn, ENetMode mode = NM_Standalone, bool deckFirst=false) {
 StubCmd::Params().clear();
 if(optIn && deckFirst) StubCmd::Params().insert("SBKeelFallbackDeck");
 for(auto& s:flags) StubCmd::Params().insert(s);
 if(optIn && !deckFirst) StubCmd::Params().insert("SBKeelFallbackDeck");
 StubAssets::Requests().clear(); StubLog::Text().clear();
 StubAssets::Exists()=[&](const std::string& p) {
  if (has(p,"/MapKit/") || has(p,"/SciFiKit/")) {
   return !((assets=="no-floorplate" && has(p,"KeelShell_FloorPlate")) ||
    (assets=="no-wallbay" && has(p,"KeelShell_WallBay.")) ||
    (assets=="no-hull" && has(p,"SM_H_FloorMetal.")) ||
    (assets=="no-hull2" && has(p,"SM_H_FloorMetal2.")));
  }
  if(has(p,"/Modular_Scifi_Mechanic_Base/")) {
   if(assets=="full" || assets=="full-mech") return true;
   if(has(p,"SM_WALL_09.")) return assets=="wall-only" || assets=="minimal-mech" || assets=="wall-season";
   if(has(p,"SM_FLOOR_05.")) return assets=="mech-floor-only" || assets=="minimal-mech";
  }
  if(has(p,"/StarterBundle/")) return assets=="full" || (has(p,"SM_FloorPanel_D.") && (assets=="season-only" || assets=="wall-season"));
  return false;
 };
 AShieldbreakArena a; a.Mode=mode; a.MapId=FName(map.c_str()); Populate(map,a.Layout);
 if(map=="Keel" && !edit.empty()) {
  auto& b=a.Layout.Blocks;
  if(edit=="one") b.erase(b.begin()+27);
  else if(edit=="asymmetric") b[27].Max.X-=20;
  else if(edit=="shift") for(int i:{26,27}) { b[i].Min.Y+=100; b[i].Max.Y+=100; }
  else if(edit=="resize") for(int i:{26,27}) { b[i].Min.Y-=400; b[i].Max.Y+=400; }
  else if(edit=="too-small") for(int i:{26,27}) { b[i].Min.Y=-900; b[i].Max.Y=900; }
  else if(edit=="third") { auto c=b[27]; c.Min.Y=4000; c.Max.Y=8000; b.Add(c); }
  else if(edit=="ramp-sentinel") { /* actual ramp groups are used, with no synthetic layout edits */ }
  else throw std::logic_error(edit);
 }
 if(id=="missing" && optIn) for(int i:{26,27}) { const auto& b=a.Layout.Blocks[i];
  std::cout << "B\t" << i << '\t' << b.Style.ToString().S << '\t' << b.Min.X << '\t' << b.Min.Y << '\t' << b.Min.Z << '\t' << b.Max.X << '\t' << b.Max.Y << '\t' << b.Max.Z << '\n'; }
 a.BuildCladding();
 std::cout << "S\t" << id << '\t' << optIn << '\t' << a.Attempts << '\t' << a.Walls << '\t' << a.Floors << '\t' << a.Season << '\t' << a.Pack << '\t' << a.Owned.size() << '\t' << a.Registered.size() << '\n';
 std::istringstream logs(StubLog::Text());
 for (std::string line; std::getline(logs,line);) if(line.starts_with("Keel fallback deck:")) std::cout << "L\t" << line << '\n';
 for(const auto* c:a.Registered) {
  std::cout << "C\t" << c->BaseName << '\t' << c->Mesh->Path << '\t' << c->bCastShadow << '\t' << c->bAffectDistanceFieldLighting << '\t' << c->Collision << '\t' << c->bRegistered << '\t' << c->MaterialWrites << '\t' << c->SurfaceCalls << '\n';
  for(const auto& t:c->Instances)
   std::cout << "T\t" << t.Loc.X << '\t' << t.Loc.Y << '\t' << t.Loc.Z << '\t' << t.Rot.Pitch << '\t' << t.Rot.Yaw << '\t' << t.Rot.Roll << '\t' << t.Scale.X << '\t' << t.Scale.Y << '\t' << t.Scale.Z << '\n';
 }
}
int main(int argc, char** argv) {
 std::cout << std::setprecision(17);
 const std::string only = argc > 1 ? argv[1] : "";
 auto pair=[&](std::string id,std::string assets="missing",std::vector<std::string> flags={}, std::string map="Keel",std::string edit="",ENetMode mode=NM_Standalone) {
  if(!only.empty() && id!=only) return;
  for(bool on:{false,true}) run(id,map,assets,edit,flags,on,mode);
 };
 for(auto p:{"missing","wall-only","season-only","mech-floor-only","minimal-mech","wall-season","full","full-mech","no-floorplate","no-wallbay","no-hull"}) pair(p,p);
 pair("season-disabled","wall-season",{"SBKeelMechFloors"});
 pair("full-mech-override","full",{"SBKeelMechFloors"});
 pair("explicit-packs-off","full",{"SBNoKeelPacks"}); pair("explicit-packkit-off","full",{"SBNoKeelPackKit"});
 pair("shell-off","missing",{"SBNoKeelShell"}); pair("alien-off","missing",{"SBNoKeelAlienSlice"});
 pair("quaternius","missing",{"SBQuaterniusClad"}); pair("cladding-off","missing",{"SBNoCladding"});
 pair("legacy-walls","wall-only",{"SBKeelPackWalls","SBKeelPackFlip"});
 pair("legacy-window","missing",{"SBKeelLegacyDeepSpace"}); pair("depth-off","missing",{"SBNoKeelDepth"});
 pair("bridges-only","missing",{"SBKeelAlienBridgesOnly"});
 if(only.empty() || only=="bridges-deck-first") for(bool on:{false,true})
  run("bridges-deck-first","Keel","missing","",{"SBKeelAlienBridgesOnly"},on,NM_Standalone,true);
 pair("tint","missing",{"SBCladTint=0.1,0.2,0.3"});
 pair("dedicated","missing",{},"Keel","",NM_DedicatedServer);
 pair("listen","missing",{},"Keel","",NM_ListenServer); pair("client","missing",{},"Keel","",NM_Client);
 for(auto m:{"Spire","Creekbed","Crucible","Bastion","Sanctum"}) pair(m,"full",{},m);
 for(auto e:{"one","asymmetric","too-small","third","shift","resize"}) pair(e,"missing",{},"Keel",e);
 pair("split-mesh","no-hull2");
}
