#include <cstdio>
#define TEXT(x) x
#define Printf(...) ignored
struct FString { static constexpr int ignored=0; };
struct FMath { static float Max(float a,float b) {return a>b?a:b;} };
struct Defaults {
float MaxShield = 70.f;
float MaxHealth = 45.f;
float RechargeDelay = 4.5f;
float RechargeDuration = 2.f;
float HealthRegenPerSecond = 30.f;
} cfg;
struct Replay {
 int A=0,Phase=0, bad=0,checks=0; float Mark=1.f,clock=0,shield=0;
 float Now(){return clock;} float ShieldOf(int){return shield;} float HealthOf(int){return cfg.MaxHealth;}
 void Check(const char* label,bool ok,int){printf("    t=%.5f ok=%d %s\n",Now()-Mark,int(ok),label);bad+=!ok; ++checks;}
 bool update(){const auto* T=&cfg; const float MaxShield=T->MaxShield, MaxHealth=T->MaxHealth;
			const float SinceHit = Now() - Mark;
			if (Phase == 0 && SinceHit >= T->RechargeDelay - 0.4f)
			{
				Check(TEXT("No recharge before the delay"), ShieldOf(A) == 0.f, FString::Printf(TEXT("shield %s at %ss"), *Num(ShieldOf(A)), *Num(SinceHit)));
				Phase = 1;
			}
			if (Phase == 1 && SinceHit >= T->RechargeDelay + T->RechargeDuration + 0.4f)
			{
				Check(TEXT("Shield refills after delay + duration"), ShieldOf(A) >= MaxShield - 0.01f, FString::Printf(TEXT("shield %s at %ss"), *Num(ShieldOf(A)), *Num(SinceHit)));
				Phase = 2;
			}
			if (Phase == 2 && SinceHit >= T->RechargeDelay + T->RechargeDuration + 0.4f + MaxHealth / FMath::Max(1.f, T->HealthRegenPerSecond) + 0.3f)
			{
				Check(TEXT("Health regenerates once the shield is full"), HealthOf(A) >= MaxHealth - 0.01f, FString::Printf(TEXT("health %s"), *Num(HealthOf(A))));
				return true;
			}
			return false;
 }
};
int main(){
 int red=0;
 for(int hz=30;hz<=120;hz*=2) for(int phase=0;phase<=1;++phase) for(int premature=0;premature<=1;++premature){
  Replay r; r.Phase=phase; bool done=false;
  printf("hz=%d entryPhase=%d premature=%d\n",hz,phase,premature);
  for(int f=1;f<=hz*14&&!done;++f){float dt=float(f)/hz;r.clock=r.Mark+dt;
   r.shield=(dt>=cfg.RechargeDelay+cfg.RechargeDuration)?cfg.MaxShield:((premature&&dt>=cfg.RechargeDelay-0.5f)?1.f:0.f);
   done=r.update();}
  printf("    done=%d checks=%d failed=%d\n",int(done),r.checks,r.bad);
  if(!done||r.checks!=3-phase||r.bad!=(phase?0:premature))return 2;
  red+=phase&&premature&&!r.bad;
 }
 printf("Premature shield missed at %d rates with inherited Phase; no Unreal data.\n",red);
 return red==3?1:3;
}
