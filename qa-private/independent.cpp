#include "ue_stub.h"
namespace ShieldbreakArenaPrivate {
#include "surfacekind.inc"
}
#include "applysurface.inc"

static constexpr const char* Package="/Game/Modular_Scifi_Mechanic_Base/Mesh/SM/SRTUCTURE/FLOOR/SM_FLOOR_08";
static const std::string MI="/Game/Shieldbreak/Art/Keel/MI_SB_Keel";
static unsigned CountFailures=0, SurfaceFailures=0;
static void Case(AShieldbreakArena& a,const char* label,const char* style,std::set<std::string> flags,bool present,
                 int count,const char* kind,bool missing,const std::vector<std::string>& tail,bool mid)
{
    const std::string path=kind ? MI+kind+".MI_SB_Keel"+kind : "";
    StubAssets::MissingPath()=missing ? path : "";
    StubCmd::Params()=std::move(flags);
    StubProbe::PackPresent()=present;
    StubProbe::Calls()=0; StubProbe::Paths().clear(); StubLog::Lines().clear(); StubMid::Pool().clear();
    UMeshComponent mesh;
    auto* result=a.ApplySurface(&mesh,FName(style),FLinearColor(.25f,.5f,.75f),2.f);
    const auto expPaths=count ? std::vector<std::string>{Package} : std::vector<std::string>{};
    const bool countOk=StubProbe::Calls()==count && StubProbe::Paths()==expPaths;
    std::vector<std::string> events;
    if(kind) events.push_back("Load "+path+(missing ? " -> null" : " -> ok"));
    if(kind && !missing) events.push_back("SetMaterial 0 "+path);
    events.insert(events.end(),tail.begin(),tail.end());
    const bool surfaceOk=events==StubLog::Lines() && (result!=nullptr)==mid;
    CountFailures+=!countOk; SurfaceFailures+=!surfaceOk;
    std::printf("%s probes=%d expected=%d (%s) material=%s\n",label,StubProbe::Calls(),count,countOk?"ok":"FAIL",surfaceOk?"ok":"FAIL");
    for(const auto& e:StubLog::Lines()) std::printf("  %s\n",e.c_str());
}
int main()
{
    AShieldbreakArena a; a.MapId=FName("Keel");
    a.BaseMaterial=StubAssets::Object("base");
    a.SurfaceMaterials.Add(FName("Panel"),StubAssets::Object("world-panel"));

    const std::vector<std::string> hazard{"SetMaterial 0 world-panel","CreateMID 0 -> mid1","mid1.vec Tint=(0.2500,0.5000,0.7500,1.0000)","mid1.get TileSize","mid1.scalar TileSize=400.0000"};
    const std::set<std::string> noAlien{"SBNoKeelAlienSlice"};
    Case(a,"floor, normal, mesh absent","floor",{},false,0,"Deck",false,{},false);
    Case(a,"wall, normal, mesh present","wall",{},true,0,"Mauve",false,{},false);
    Case(a,"normal ramp, mesh absent","ramp",{},false,0,"MauveDark",false,{},false);
    Case(a,"normal slide, mesh present","slide",{},true,0,"MauveDark",false,{},false);
    Case(a,"cover, no alien","cover",noAlien,true,0,"Plate",false,{},false);
    Case(a,"unknown, no alien","bogus",noAlien,true,0,nullptr,false,hazard,true);
    Case(a,"pack kit disabled, mesh present","ramp",{"SBNoKeelAlienSlice","SBNoKeelPackKit"},true,0,"Hazard",false,{},false);
    Case(a,"packs disabled, mesh present","slide",{"SBNoKeelAlienSlice","SBNoKeelPacks"},true,0,"Hazard",false,{},false);
    Case(a,"both toggles disabled, mesh present","ramp",{"SBNoKeelAlienSlice","SBNoKeelPacks","SBNoKeelPackKit"},true,0,"Hazard",false,{},false);
    for(bool p:{true,false,true,false}) {
        Case(a,p?"alternating A (present)":"alternating B (absent)","ramp",noAlien,p,1,p?"Frame":"Hazard",false,{},false);
    }
    Case(a,"only Frame missing; Hazard available","ramp",noAlien,true,1,"Frame",true,hazard,true);
    Case(a,"only Hazard missing; Frame available","slide",noAlien,false,1,"Hazard",true,hazard,true);
    Case(a,"legacy ramp","ramp",{"SBNoKeelAlienSlice","SBLegacyKeelHull"},true,0,nullptr,false,hazard,true);
    a.MapId=FName("Spire");
    Case(a,"non-Keel slide","slide",noAlien,true,0,nullptr,false,hazard,true);
    std::printf("count_failures=%u surface_failures=%u\n",CountFailures,SurfaceFailures);
    return SurfaceFailures ? 2 : CountFailures ? 1 : 0;
}
