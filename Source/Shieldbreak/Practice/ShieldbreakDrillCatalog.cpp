#include "Practice/ShieldbreakDrillCatalog.h"

#include "Game/ShieldbreakMaps.h"
#include "Internationalization/Text.h"

#define LOCTEXT_NAMESPACE "ShieldbreakDrills"

// Numbers in the prompts were checked against the code at 43ea610b. Where the design text and the shipped game disagree,
// the text follows the game (zoom is a press, the Aegis is picked up by walking over it, two rifle bursts do not kill a
// bare player, and so on). The vent percentages are not written here: they come from the shield tuning at runtime.
namespace ShieldbreakDrillCatalogPrivate
{
	FDrillStepDef Step(const TCHAR* StepId, const TCHAR* CheckId, const FText& Kbm, const FText& Pad, const FText& Secondary = FText::GetEmpty(), float SplitPar = 0.f)
	{
		FDrillStepDef Result;
		Result.StepId = FName(StepId);
		Result.CheckId = FName(CheckId);
		Result.Prompt.Kbm = Kbm;
		Result.Prompt.Pad = Pad;
		Result.Prompt.Secondary = Secondary;
		Result.SplitPar = SplitPar;
		return Result;
	}

	FDrillObjectiveLine Goal(const TCHAR* Id, const FText& Label, int32 MaxPoints)
	{
		return { FName(Id), Label, MaxPoints };
	}

	FDrillPenaltyLine Penalty(const TCHAR* Id, const FText& Label, int32 Points, int32 MaxTotal = 0)
	{
		return { FName(Id), Label, Points, MaxTotal };
	}

	/** Movement and shields: D01, D03-D08. */
	void AddMovementAndShieldDrills(TMap<FName, FDrillDefinition>& Out)
	{
		{
			FDrillDefinition D;
			D.Id = TEXT("D01");
			D.Name = LOCTEXT("D01Name", "First Steps");
			D.Teaches = LOCTEXT("D01Teaches", "Move, look, jump, sprint");
			D.Goal = LOCTEXT("D01Goal", "Reach each amber gate. Moving well is half of every fight.");
			D.Par = 60.f;
			D.TimeLimit = 150.f;
			D.Steps =
			{
				Step(TEXT("Move"), TEXT("Gate"),
					LOCTEXT("D01MoveK", "Move with [{MoveForward}] [{MoveLeft}] [{MoveBack}] [{MoveRight}] - walk through the amber gate."),
					LOCTEXT("D01MoveP", "Move with [Left Stick] - walk through the amber gate."), FText::GetEmpty(), 15.f),
				Step(TEXT("Look"), TEXT("Gate"),
					LOCTEXT("D01LookK", "Aim with the [Mouse] as you move - turn around and keep the next gate centered."),
					LOCTEXT("D01LookP", "Aim with the [Right Stick] as you move - turn around and keep the next gate centered."), FText::GetEmpty(), 15.f),
				// The design says "jump the gap"; Keel has no gap here, so the jump is onto a cover block 130 high.
				Step(TEXT("Jump"), TEXT("Gate"),
					LOCTEXT("D01JumpK", "Back down and out the side door. Press [{Jump}] to jump up onto the block."),
					LOCTEXT("D01JumpP", "Back down and out the side door. Press [A] to jump up onto the block."), FText::GetEmpty(), 15.f),
				Step(TEXT("Sprint"), TEXT("Gate"),
					LOCTEXT("D01SprintK", "Hold [{Sprint}] to sprint - reach the last gate fast."),
					LOCTEXT("D01SprintP", "Hold [L3] to sprint - reach the last gate fast."),
					LOCTEXT("D01SprintWhy", "You can sprint in any direction. Firing stops your sprint."), 15.f),
			};
			D.Objectives =
			{
				Goal(TEXT("Move"), LOCTEXT("D01Gate1", "Gate 1 inside 15 s"), 100),
				Goal(TEXT("Look"), LOCTEXT("D01Gate2", "Gate 2 inside 15 s"), 100),
				Goal(TEXT("Jump"), LOCTEXT("D01Gate3", "Gate 3 inside 15 s"), 100),
				Goal(TEXT("Sprint"), LOCTEXT("D01Gate4", "Gate 4 inside 15 s"), 100),
			};
			D.Penalties = { Penalty(TEXT("Respawn"), LOCTEXT("D01Respawn", "Respawn"), 25) };
			D.Feedback =
			{
				{ EDrillReason::SprintNotUsed, LOCTEXT("D01SprintNotUsed", "Sprinting is free speed - hold it whenever you're not shooting.") },
			};
			D.bLive = true;
			Out.Add(D.Id, D);
		}
		{
			FDrillDefinition D;
			D.Id = TEXT("D03");
			D.Name = LOCTEXT("D03Name", "Slide");
			D.Teaches = LOCTEXT("D03Teaches", "Sprint into a slide, steering, exit speed");
			D.Goal = LOCTEXT("D03Goal", "Sprint, then crouch to slide. Sliding makes you fast and hard to hit.");
			D.Par = 60.f;
			D.TimeLimit = 120.f;
			D.Steps =
			{
				Step(TEXT("Sprint"), TEXT("SprintSpeed"),
					LOCTEXT("D03SprintK", "Hold [{Sprint}] to sprint. Above 650 your speed shows at the bottom of the screen."),
					LOCTEXT("D03SprintP", "Hold [L3] to sprint. Above 650 your speed shows at the bottom of the screen.")),
				Step(TEXT("Slide"), TEXT("SlideStart"),
					LOCTEXT("D03SlideK", "While sprinting, hold [{CrouchSlide}] to slide."),
					LOCTEXT("D03SlideP", "While sprinting, hold [B] to slide."),
					LOCTEXT("D03SlideWhy", "Start it just before the first gate: a slide only lasts about a second.")),
				Step(TEXT("Steer"), TEXT("SlideGates"),
					LOCTEXT("D03SteerK", "Steer the slide with [{MoveLeft}] / [{MoveRight}] - pass through all 3 gates."),
					LOCTEXT("D03SteerP", "Steer with [Left Stick] - pass through all 3 gates."),
					LOCTEXT("D03SteerWhy", "Slide ran out? Go back, sprint and slide again.")),
				Step(TEXT("Exit"), TEXT("SlideFinish"),
					LOCTEXT("D03ExitK", "Let go of [{CrouchSlide}] to stand - or keep sliding to the finish."),
					LOCTEXT("D03ExitP", "Release [B] to stand - or keep sliding to the finish.")),
			};
			D.Objectives =
			{
				Goal(TEXT("Gate1"), LOCTEXT("D03Gate1", "First gate in one slide"), 100),
				Goal(TEXT("Gate2"), LOCTEXT("D03Gate2", "Second gate in one slide"), 100),
				Goal(TEXT("Gate3"), LOCTEXT("D03Gate3", "Third gate in one slide"), 100),
				Goal(TEXT("PeakSpeed"), LOCTEXT("D03Peak", "Slide speed 1200 or more"), 100),
			};
			D.Penalties = { Penalty(TEXT("SlideSlow"), LOCTEXT("D03SlideSlowPenalty", "Crouched too slow to slide"), 10, 50) };
			D.Feedback =
			{
				{ EDrillReason::SlideSlow, LOCTEXT("D03SlideSlow", "Too slow - a slide only starts from a sprint (650+). Sprint first, then crouch.") },
				{ EDrillReason::SlideExitedEarly, LOCTEXT("D03SlideExited", "Keep crouch held - letting go stands you up and kills the slide.") },
			};
			D.bLive = true;
			Out.Add(D.Id, D);
		}
		{
			FDrillDefinition D;
			D.Id = TEXT("D04");
			D.Name = LOCTEXT("D04Name", "Momentum Carry");
			D.Teaches = LOCTEXT("D04Teaches", "Slide-jump carry, chained slides, the air-spread trade");
			D.Goal = LOCTEXT("D04Goal", "Jump out of a slide and your speed comes with you. That's Momentum Carry.");
			D.Par = 75.f;
			D.TimeLimit = 150.f;
			D.Steps =
			{
				Step(TEXT("Slide"), TEXT("SlideStart"),
					LOCTEXT("D04SlideK", "Sprint down the ramp and hold [{CrouchSlide}] to slide - downhill slides carry further."),
					LOCTEXT("D04SlideP", "Sprint down the ramp and hold [B] to slide - downhill slides carry further.")),
				Step(TEXT("Carry"), TEXT("CarryStart"),
					LOCTEXT("D04CarryK", "While sliding, press [{Jump}] to jump - keep your speed in the air."),
					LOCTEXT("D04CarryP", "While sliding, press [A] to jump - keep your speed in the air."),
					LOCTEXT("D04CarryWhy", "The CARRY tag under your speed means it's working.")),
				Step(TEXT("Rings"), TEXT("CarryRings"),
					LOCTEXT("D04RingsK", "Fly through both rings. Land in the amber zone."),
					LOCTEXT("D04RingsP", "Fly through both rings. Land in the amber zone."),
					LOCTEXT("D04RingsWhy", "Missed one? Go back to the top of the ramp and slide again.")),
				Step(TEXT("Chain"), TEXT("CarryChain"),
					LOCTEXT("D04ChainK", "Slide again the moment you land - chain two carries to the finish."),
					LOCTEXT("D04ChainP", "Slide again the moment you land - chain two carries to the finish."),
					LOCTEXT("D04ChainWhy", "You have half a second to slide, then jump. Missed it? Go back to the top and carry over again.")),
			};
			D.Objectives =
			{
				Goal(TEXT("Ring1"), LOCTEXT("D04Ring1", "First ring"), 100),
				Goal(TEXT("Ring2"), LOCTEXT("D04Ring2", "Second ring"), 100),
				Goal(TEXT("Chain"), LOCTEXT("D04ChainLine", "Chained carry"), 150),
				Goal(TEXT("InnerRing"), LOCTEXT("D04Inner", "Landed in the inner ring"), 50),
			};
			D.Penalties = { Penalty(TEXT("CarryLanded"), LOCTEXT("D04PlainJump", "Plain jump, no carry"), 10) };
			D.Feedback =
			{
				{ EDrillReason::NoSlideBeforeJump, LOCTEXT("D04NoSlide", "Jump from inside the slide - a plain jump doesn't carry anything.") },
				{ EDrillReason::CarryLanded, LOCTEXT("D04Landed", "You touched the ground before the ring. Jump later in the slide, while you're still fast.") },
			};
			D.bLive = true;
			Out.Add(D.Id, D);
		}
		{
			FDrillDefinition D;
			D.Id = TEXT("D05");
			D.Name = LOCTEXT("D05Name", "High Ledges");
			D.Teaches = LOCTEXT("D05Teaches", "Crouch-jump and Power Jump");
			D.Goal = LOCTEXT("D05Goal", "Two ledges. The first needs a crouch-jump. The second needs a Power Jump.");
			D.Par = 90.f;
			D.Steps =
			{
				Step(TEXT("A1"), TEXT("JumpAtLedge"),
					LOCTEXT("D05A1K", "Press [{Jump}] to jump toward the ledge."),
					LOCTEXT("D05A1P", "Press [A] to jump toward the ledge.")),
				Step(TEXT("A2"), TEXT("ReachLedgeA"),
					LOCTEXT("D05A2K", "In the air, hold [{CrouchSlide}] to crouch - pull your legs up onto the ledge."),
					LOCTEXT("D05A2P", "In the air, hold [B] to crouch - pull your legs up onto the ledge.")),
				Step(TEXT("B1"), TEXT("PowerCharge"),
					LOCTEXT("D05B1K", "Go to the marker. Crouch with [{CrouchSlide}], then hold [{Jump}] - keep holding to charge the Power Jump."),
					LOCTEXT("D05B1P", "Go to the marker. Hold [B] to crouch, then hold [A] to charge the Power Jump."),
					LOCTEXT("D05B1Why", "Charging slows you to a crawl. A full charge takes half a second.")),
				Step(TEXT("B2"), TEXT("ReachLedgeB"),
					LOCTEXT("D05B2K", "Release [{Jump}] to launch."),
					LOCTEXT("D05B2P", "Release [A] to launch."),
					LOCTEXT("D05B2Why", "Missed the ledge? Crouch below it and charge again.")),
			};
			D.Objectives =
			{
				Goal(TEXT("PartA"), LOCTEXT("D05PartA", "Crouch-jump on the first try"), 150),
				Goal(TEXT("Charge"), LOCTEXT("D05Charge", "Power Jump charge"), 150),
				Goal(TEXT("Attempts"), LOCTEXT("D05Attempts", "Few attempts"), 100),
			};
			D.Feedback =
			{
				{ EDrillReason::JumpedFlat, LOCTEXT("D05Flat", "You hit the ledge at full height - crouch in the air to tuck up onto it.") },
				{ EDrillReason::PowerReleasedEarly, LOCTEXT("D05Early", "Released too soon - hold until the charge is full.") },
				{ EDrillReason::PowerNotCrouched, LOCTEXT("D05NotCrouched", "Power Jump only charges while you're crouched on the ground.") },
			};
			D.bLive = true;
			Out.Add(D.Id, D);
		}
		{
			FDrillDefinition D;
			D.Id = TEXT("D06");
			D.bLive = true;
			D.Name = LOCTEXT("D06Name", "Live to Recharge");
			D.Teaches = LOCTEXT("D06Teaches", "Shield break, breaking line of sight, the recharge delay and refill");
			D.Goal = LOCTEXT("D06Goal", "Your shield is not your health. When it pops, get safe and let it come back.");
			D.Par = 75.f;
			D.TimeLimit = 180.f;
			D.Steps =
			{
				Step(TEXT("Break"), TEXT("ShieldBroken"),
					LOCTEXT("D06BreakK", "Trade fire with the bot - let it pop your shield. [{Fire}] to fire back if you like."),
					LOCTEXT("D06BreakP", "Trade fire with the bot - let it pop your shield. [RT] to fire back if you like."),
					LOCTEXT("D06BreakWhy", "This step ends when your shield breaks.")),
				Step(TEXT("Cover"), TEXT("BrokeSight"),
					LOCTEXT("D06CoverK", "Shield down! Break line of sight - get behind cover and stay there."),
					LOCTEXT("D06CoverP", "Shield down! Break line of sight - get behind cover and stay there."),
					// The design's "two clean bursts kill you" does not hold: two bursts are 39 damage and health is 45.
					LOCTEXT("D06CoverWhy", "Your health is only 45, and it won't refill until your shield is full.")),
				Step(TEXT("Recharge"), TEXT("ShieldFull"),
					LOCTEXT("D06RechargeK", "Stay safe. 4.5 seconds of no damage, then 2 seconds to refill."),
					LOCTEXT("D06RechargeP", "Stay safe. 4.5 seconds of no damage, then 2 seconds to refill."),
					LOCTEXT("D06RechargeWhy", "The shield bar at the top fills back up as it recharges.")),
				Step(TEXT("Finish"), TEXT("KillTarget"),
					LOCTEXT("D06FinishK", "Shield full - your health is refilling too. Push out and finish the bot."),
					LOCTEXT("D06FinishP", "Shield full - your health is refilling too. Push out and finish the bot.")),
			};
			D.Objectives =
			{
				Goal(TEXT("LowDamage"), LOCTEXT("D06Low", "Little damage while the shield was down"), 200),
				Goal(TEXT("FastRecharge"), LOCTEXT("D06Fast", "Shield back inside 8 s"), 100),
				Goal(TEXT("FullShieldKill"), LOCTEXT("D06Kill", "Kill with a full shield"), 100),
			};
			D.Penalties = { Penalty(TEXT("Peek"), LOCTEXT("D06Peek", "Hit while recharging"), 25) };
			D.Feedback =
			{
				{ EDrillReason::PeekedEarly, LOCTEXT("D06Peeked", "You took damage at {0} s - the {1}-second timer restarts with every hit. Stay behind cover until the bar is full.") },
				{ EDrillReason::StoodInOpen, LOCTEXT("D06Open", "You waited in the open. The shield came back, but a real opponent pushes you there. Use cover.") },
			};
			Out.Add(D.Id, D);
		}
		{
			FDrillDefinition D;
			D.Id = TEXT("D07");
			D.bLive = true;
			D.Name = LOCTEXT("D07Name", "Overcharge Vent");
			D.Teaches = LOCTEXT("D07Teaches", "Vent timing, its reward, and what a miss costs");
			D.Goal = LOCTEXT("D07Goal", "During recharge, tap Vent as the marker crosses the amber zone: full shield, instantly, plus overshield. The drill will pop your shield. Watch the bar.");
			D.Par = 90.f;
			D.Loadout = EDrillLoadout::NoFiring;
			D.Grenades = 0;
			D.Cycles = 3;
			D.MaxCycles = 6;
			D.Steps =
			{
				Step(TEXT("Watch"), TEXT("RechargeStarted"),
					LOCTEXT("D07WatchK", "Wait for recharge. Watch the white marker sweep the bar."),
					LOCTEXT("D07WatchP", "Wait for recharge. Watch the white marker sweep the bar.")),
				Step(TEXT("Vent"), TEXT("VentSuccess"),
					LOCTEXT("D07VentK", "Press [{ReloadVent}] the instant the marker is inside the amber zone."),
					LOCTEXT("D07VentP", "Press [X] the instant the marker is inside the amber zone."),
					LOCTEXT("D07VentWhy", "Too early or too late restarts your recharge from empty. One try per recharge.")),
			};
			// Design: 100 per vent plus up to 33 for centring, which tops out at 399. Split so a perfect run is exactly 400.
			D.Objectives =
			{
				Goal(TEXT("Vents"), LOCTEXT("D07Vents", "Vents landed (100 each)"), 300),
				Goal(TEXT("Centre"), LOCTEXT("D07Centre", "Close to dead centre"), 100),
			};
			D.Penalties = { Penalty(TEXT("VentMiss"), LOCTEXT("D07Miss", "Vent miss"), 40) };
			// {0} = where the marker was, {1} = the edge of the zone; both percentages from GetTuningData() at runtime.
			D.Feedback =
			{
				{ EDrillReason::VentEarly, LOCTEXT("D07Early", "Too early - the marker was at {0}% and the zone starts at {1}%. Wait a beat longer.") },
				{ EDrillReason::VentLate, LOCTEXT("D07Late", "Too late - the marker was at {0}% and the zone ends at {1}%. Press as it enters, don't chase it.") },
				{ EDrillReason::VentWrongTime, LOCTEXT("D07Wrong", "Vent only works during recharge, while the marker sweeps.") },
			};
			Out.Add(D.Id, D);
		}
		{
			FDrillDefinition D;
			D.Id = TEXT("D08");
			D.bLive = true;
			D.Name = LOCTEXT("D08Name", "Break Pulse");
			D.Teaches = LOCTEXT("D08Teaches", "Melee the instant your shield pops, and what it costs");
			D.Goal = LOCTEXT("D08Goal", "The instant your shield pops, melee. Fast enough, and the pop fights back.");
			D.Par = 90.f;
			D.Cycles = 2;
			D.MaxCycles = 5;
			D.Steps =
			{
				Step(TEXT("Strip"), TEXT("ShieldBroken"),
					LOCTEXT("D08StripK", "Let the bot strip your shield. Keep it in front of you, close."),
					LOCTEXT("D08StripP", "Let the bot strip your shield. Keep it in front of you, close.")),
				Step(TEXT("Pulse"), TEXT("PulseHit"),
					LOCTEXT("D08PulseK", "The moment your shield pops, press [{Melee}]!"),
					LOCTEXT("D08PulseP", "The moment your shield pops, press [RB]!"),
					LOCTEXT("D08PulseWhy", "A pulse knocks them back and damages their shield. Your own recharge starts 2 seconds later - that's the trade.")),
			};
			D.Objectives =
			{
				Goal(TEXT("Pulse1"), LOCTEXT("D08Pulse1", "First pulse"), 200),
				Goal(TEXT("Pulse2"), LOCTEXT("D08Pulse2", "Second pulse"), 200),
			};
			D.Penalties = { Penalty(TEXT("LateMelee"), LOCTEXT("D08LateMelee", "Late: a normal melee"), 20) };
			D.Feedback =
			{
				{ EDrillReason::PulseLate, LOCTEXT("D08Late", "Melee at {0} ms - the pulse window is {1} ms from the pop. Press it on the pop sound.") },
				{ EDrillReason::PulseNoMelee, LOCTEXT("D08None", "No melee came. The window is gone before you can think - the press has to be a reflex.") },
				{ EDrillReason::PulseOutOfRange, LOCTEXT("D08Range", "The pulse only reaches {0} meters. Save it for an enemy close enough to hit.") },
			};
			Out.Add(D.Id, D);
		}
	}

	/** Combat core: D02, D09-D13. */
	void AddCombatDrills(TMap<FName, FDrillDefinition>& Out)
	{
		{
			FDrillDefinition D;
			D.Id = TEXT("D02");
			D.bLive = true;
			D.Name = LOCTEXT("D02Name", "Strafe Duel");
			D.Teaches = LOCTEXT("D02Teaches", "Strafing, burst rhythm, reading hit markers");
			D.Goal = LOCTEXT("D02Goal", "Kill the strafing bot with your Battle Rifle. Keep moving - standing still is how you die.");
			D.Par = 90.f;
			D.TimeLimit = 150.f;
			D.Loadout = EDrillLoadout::BattleRifleOnly;
			D.Grenades = 0;
			D.Steps =
			{
				Step(TEXT("Fire"), TEXT("BreakTargetShield"),
					LOCTEXT("D02FireK", "Hold [{Fire}] to fire bursts - the Battle Rifle fires 3 rounds per burst. Strafe with [{MoveLeft}] and [{MoveRight}] while you shoot."),
					LOCTEXT("D02FireP", "Hold [RT] to fire bursts - the Battle Rifle fires 3 rounds per burst. Strafe with [Left Stick] while you shoot."),
					LOCTEXT("D02FireWhy", "Watch the marker: it flashes when you hit, and bursts outward when their shield pops.")),
				Step(TEXT("Finish"), TEXT("KillTarget"),
					// Not "one more burst": 45 health takes three body bursts, or one headshot.
					LOCTEXT("D02FinishK", "Shield's down - aim for the head to finish it."),
					LOCTEXT("D02FinishP", "Shield's down - aim for the head to finish it.")),
			};
			D.Objectives =
			{
				Goal(TEXT("Accuracy"), LOCTEXT("D02Accuracy", "Accuracy"), 200),
				Goal(TEXT("KillSpeed"), LOCTEXT("D02Speed", "Fast finish after the first hit"), 100),
				Goal(TEXT("ShieldLeft"), LOCTEXT("D02Shield", "Shield left at the kill"), 100),
			};
			D.Penalties =
			{
				Penalty(TEXT("Death"), LOCTEXT("D02Death", "Death"), 100),
				Penalty(TEXT("StoodStill"), LOCTEXT("D02Stood", "Stood still under fire"), 10, 50),
			};
			D.Feedback =
			{
				{ EDrillReason::LowAccuracy, LOCTEXT("D02LowAccuracy", "Fire in bursts and let the spread settle - hold the trigger down only at close range.") },
				{ EDrillReason::StoodStill, LOCTEXT("D02StoodStill", "You took damage standing still. Strafe between bursts: a moving target is a hard target.") },
			};
			Out.Add(D.Id, D);
		}
		{
			FDrillDefinition D;
			D.Id = TEXT("D09");
			D.bLive = true;
			D.Name = LOCTEXT("D09Name", "Melee & Assassination");
			D.Teaches = LOCTEXT("D09Teaches", "Melee damage, the lunge, the cooldown, hits from behind");
			D.Goal = LOCTEXT("D09Goal", "A melee strips a full shield in one hit. From behind, it kills in one hit.");
			D.Par = 75.f;
			D.TimeLimit = 120.f;
			D.Grenades = 0;
			D.Steps =
			{
				Step(TEXT("Strip"), TEXT("MeleeStrip"),
					LOCTEXT("D09StripK", "Walk at the front dummy and press [{Melee}] - melee lunges the last step for you."),
					LOCTEXT("D09StripP", "Walk at the front dummy and press [RB] - melee lunges the last step for you."),
					LOCTEXT("D09StripWhy", "Guns won't count here.")),
				Step(TEXT("Kill"), TEXT("MeleeKill"),
					LOCTEXT("D09KillK", "Again - [{Melee}]. Two melees kill."),
					LOCTEXT("D09KillP", "Again - [RB]. Two melees kill.")),
				Step(TEXT("Behind"), TEXT("Assassinate"),
					LOCTEXT("D09BehindK", "Now the turned dummy: get behind it and press [{Melee}]."),
					LOCTEXT("D09BehindP", "Now the turned dummy: get behind it and press [RB]."),
					LOCTEXT("D09BehindWhy", "Behind means behind - its back to you. One hit.")),
			};
			// Design budgets 150 + 200 = 350; scaled to 400 (and the frontal fallback on the second dummy from 50 to 60).
			D.Objectives =
			{
				Goal(TEXT("CleanKill"), LOCTEXT("D09Clean", "Front dummy in exactly two melees"), 170),
				Goal(TEXT("Assassination"), LOCTEXT("D09Assassin", "Second dummy from behind, first try"), 230),
			};
			D.Penalties = { Penalty(TEXT("Whiff"), LOCTEXT("D09Whiff", "Missed swing"), 10) };
			D.Feedback =
			{
				{ EDrillReason::MeleeWhiff, LOCTEXT("D09Far", "Too far - the lunge only covers the last step or two. Close in first.") },
				{ EDrillReason::NotBehind, LOCTEXT("D09Front", "That was its front. Circle to its back - the kill needs you behind it.") },
			};
			D.Penalties.Add(Penalty(TEXT("Death"), LOCTEXT("D09Death", "Death"), 100));
			Out.Add(D.Id, D);
		}
		{
			FDrillDefinition D;
			D.Id = TEXT("D10");
			D.bLive = true;
			D.Name = LOCTEXT("D10Name", "Swap & Finish");
			D.Teaches = LOCTEXT("D10Teaches", "Strip with the rifle, swap, finish with the Sidearm");
			D.Goal = LOCTEXT("D10Goal", "Strip the shield with the Rifle, swap, finish with the Sidearm. Never reload mid-fight.");
			D.Par = 75.f;
			D.TimeLimit = 150.f;
			D.Cycles = 3;
			D.Grenades = 0;
			D.Steps =
			{
				Step(TEXT("Strip"), TEXT("BreakTargetShield"),
					LOCTEXT("D10StripK", "Strip its shield with the Battle Rifle - [{Fire}]."),
					LOCTEXT("D10StripP", "Strip its shield with the Battle Rifle - [RT].")),
				Step(TEXT("Swap"), TEXT("SwapWeapon"),
					LOCTEXT("D10SwapK", "Shield's down - swap! Press [{SwapWeapon}]."),
					LOCTEXT("D10SwapP", "Shield's down - swap! Press [Y]."),
					LOCTEXT("D10SwapWhy", "Swapping is faster than reloading. A headshot from either gun kills once the shield is down.")),
				Step(TEXT("Finish"), TEXT("SidearmKill"),
					LOCTEXT("D10FinishK", "Finish it: Sidearm headshot - [{Fire}]."),
					LOCTEXT("D10FinishP", "Finish it: Sidearm headshot - [RT].")),
			};
			// Design: 120 per headshot finish and 40 per fast swap over three kills (480, capped). Same 3:1 split, out of 400.
			D.Objectives =
			{
				Goal(TEXT("Finish"), LOCTEXT("D10FinishLine", "Sidearm finishes (headshots score full)"), 300),
				Goal(TEXT("SwapSpeed"), LOCTEXT("D10SwapLine", "Swaps inside 0.8 s of the pop"), 100),
			};
			D.Penalties = { Penalty(TEXT("Reload"), LOCTEXT("D10Reload", "Reloaded during a kill"), 30) };
			D.Feedback =
			{
				{ EDrillReason::SlowSwap, LOCTEXT("D10Slow", "The swap took {0} s - finish them before they can recharge. Swap on the pop.") },
				{ EDrillReason::ReloadedMidFight, LOCTEXT("D10Reloaded", "You reloaded with a loaded Sidearm on your hip. Swap first; reload when it's safe.") },
			};
			D.Penalties.Add(Penalty(TEXT("Death"), LOCTEXT("D10Death", "Death"), 100));
			Out.Add(D.Id, D);
		}
		{
			FDrillDefinition D;
			D.Id = TEXT("D11");
			D.bLive = true;
			D.Name = LOCTEXT("D11Name", "Zoom & Precision");
			D.Teaches = LOCTEXT("D11Teaches", "Zoom levels, steadier shots, the Sniper headshot");
			D.Goal = LOCTEXT("D11Goal", "Zoom halves your spread. Crouching helps too. The Sniper doesn't care about shields - if it's a headshot.");
			D.Par = 120.f;
			D.TimeLimit = 240.f;
			D.Grenades = 0;
			D.Steps =
			{
				// Zoom is a press that toggles, not a hold: hip, first zoom, and on the Sniper a second, longer one.
				Step(TEXT("A1"), TEXT("KillNear"),
					LOCTEXT("D11A1K", "Press [{Zoom}] to zoom. Kill the near dummy with the Battle Rifle."),
					LOCTEXT("D11A1P", "Click [Right Stick] to zoom. Kill the near dummy with the Battle Rifle.")),
				Step(TEXT("A2"), TEXT("ShotWhileZoomed"),
					LOCTEXT("D11A2K", "Crouch with [{CrouchSlide}] and shoot the middle dummy zoomed - crouched and zoomed is your steadiest shot."),
					LOCTEXT("D11A2P", "Hold [B] to crouch and shoot the middle dummy zoomed - crouched and zoomed is your steadiest shot.")),
				Step(TEXT("A3"), TEXT("KillMid"),
					LOCTEXT("D11A3K", "Getting shot drops your zoom. Press [{Zoom}] again and finish the middle dummy."),
					LOCTEXT("D11A3P", "Getting shot drops your zoom. Click [Right Stick] again and finish the middle dummy.")),
				Step(TEXT("B1"), TEXT("PickUpSniper"),
					LOCTEXT("D11B1K", "Pick up the Sniper Rifle - walk over it and press [{Interact}]."),
					LOCTEXT("D11B1P", "Pick up the Sniper Rifle - walk over it and press [D-Pad Up].")),
				Step(TEXT("B2"), TEXT("SniperHeadshot"),
					LOCTEXT("D11B2K", "Press [{Zoom}] once to zoom and again for the long scope. Headshot the far dummy."),
					LOCTEXT("D11B2P", "Click [Right Stick] once to zoom and again for the long scope. Headshot the far dummy."),
					LOCTEXT("D11B2Why", "A Sniper headshot kills through a full shield. A body shot doesn't: two of those, or aim high.")),
			};
			D.Objectives =
			{
				Goal(TEXT("NearZoomed"), LOCTEXT("D11Near", "Near dummy: 80% of hits zoomed"), 100),
				Goal(TEXT("MidZoomed"), LOCTEXT("D11Mid", "Middle dummy: 80% of hits zoomed"), 100),
				Goal(TEXT("FarHeadshot"), LOCTEXT("D11Far", "Sniper headshot, first shot"), 200),
			};
			D.Penalties = { Penalty(TEXT("SniperBody"), LOCTEXT("D11BodyPenalty", "Sniper body shot"), 25) };
			D.Feedback =
			{
				{ EDrillReason::UnzoomedHits, LOCTEXT("D11Unzoomed", "Those hits landed unzoomed at long range - you got away with it here. Zoomed, your spread halves.") },
				{ EDrillReason::SniperBody, LOCTEXT("D11Body", "Body shot: the shield ate it. The Sniper's one-shot kill is the headshot - it goes straight through shields.") },
			};
			D.Penalties.Add(Penalty(TEXT("Death"), LOCTEXT("D11Death", "Death"), 100));
			Out.Add(D.Id, D);
		}
		{
			FDrillDefinition D;
			D.Id = TEXT("D12");
			D.bLive = true;
			D.Name = LOCTEXT("D12Name", "Grenade Craft");
			D.Teaches = LOCTEXT("D12Teaches", "The arc, the bounce, and the fuse that starts on it");
			D.Goal = LOCTEXT("D12Goal", "Grenades bounce, then tick for a second, then burst. Time the bounce.");
			D.Par = 90.f;
			D.Grenades = 4;
			D.MaxCycles = 3;
			D.Steps =
			{
				Step(TEXT("Open"), TEXT("GrenadeOpen"),
					LOCTEXT("D12OpenK", "Throw a grenade at the open dummy - press [{Grenade}]. Aim a little high; it arcs."),
					LOCTEXT("D12OpenP", "Throw a grenade at the open dummy - press [LB]. Aim a little high; it arcs."),
					LOCTEXT("D12OpenWhy", "Guns won't count here. One grenade won't kill a fresh target alone - follow it up.")),
				Step(TEXT("Pair"), TEXT("GrenadePair"),
					LOCTEXT("D12PairK", "Now the pair behind the wall: bounce [{Grenade}] off the ground so it lands behind."),
					LOCTEXT("D12PairP", "Now the pair behind the wall: bounce [LB] off the ground so it lands behind."),
					LOCTEXT("D12PairWhy", "The fuse starts at the first bounce: 1.1 seconds. Land it close - damage falls off fast.")),
				Step(TEXT("Bank"), TEXT("GrenadeBank"),
					LOCTEXT("D12BankK", "Bank one off the side wall into the marked lane - [{Grenade}]."),
					LOCTEXT("D12BankP", "Bank one off the side wall into the marked lane - [LB].")),
			};
			// 100 for each of the four targets; two with one grenade adds 100, and the line caps at 400.
			D.Objectives = { Goal(TEXT("Targets"), LOCTEXT("D12Targets", "Targets down (two at once scores extra)"), 400) };
			D.Penalties = { Penalty(TEXT("Wasted"), LOCTEXT("D12Wasted", "Grenade that hit nothing"), 10) };
			D.Feedback =
			{
				{ EDrillReason::FuseTooFar, LOCTEXT("D12Far", "It went off too far away - past 5 meters it does nothing. Bounce it to them.") },
				{ EDrillReason::Airburst, LOCTEXT("D12Air", "It never bounced, so it used the long 4-second fuse and burst in the air. Throw lower - the short fuse starts on the bounce.") },
			};
			D.Penalties.Add(Penalty(TEXT("Death"), LOCTEXT("D12Death", "Death"), 100));
			Out.Add(D.Id, D);
		}
		{
			FDrillDefinition D;
			D.Id = TEXT("D13");
			D.bLive = true;
			D.Name = LOCTEXT("D13Name", "Grenade Jump");
			D.Teaches = LOCTEXT("D13Teaches", "Launching yourself with your own grenade, and what it costs");
			D.Goal = LOCTEXT("D13Goal", "Your grenades launch you. It hurts. Sometimes it's worth it. The drill patches you up between tries; a real match won't.");
			D.Par = 75.f;
			D.Grenades = 4;
			D.MaxCycles = 2;
			D.Steps =
			{
				Step(TEXT("Throw"), TEXT("GrenadeAtFeet"),
					LOCTEXT("D13ThrowK", "Throw a grenade at your feet - [{Grenade}], aimed down."),
					LOCTEXT("D13ThrowP", "Throw a grenade at your feet - [LB], aimed down.")),
				Step(TEXT("Launch"), TEXT("GrenadeLaunch"),
					LOCTEXT("D13LaunchK", "Stand over it. When it goes off, press [{Jump}] as the blast lifts you."),
					LOCTEXT("D13LaunchP", "Stand over it. When it goes off, press [A] as the blast lifts you."),
					LOCTEXT("D13LaunchWhy", "Too far from it, no launch. About a body length is right.")),
				Step(TEXT("Land"), TEXT("ReachLedge"),
					LOCTEXT("D13LandK", "Steer in the air onto the ledge."),
					LOCTEXT("D13LandP", "Steer in the air onto the ledge.")),
			};
			D.Objectives =
			{
				Goal(TEXT("FewGrenades"), LOCTEXT("D13Few", "Few grenades used"), 300),
				Goal(TEXT("Vitals"), LOCTEXT("D13Vitals", "Shield and health left"), 100),
			};
			D.Penalties = { Penalty(TEXT("NoLaunch"), LOCTEXT("D13NoLaunchPenalty", "Blast without a launch"), 25) };
			D.Feedback =
			{
				{ EDrillReason::NoLaunch, LOCTEXT("D13NoLaunch", "No launch - you were too far from the blast, or the grenade rolled away. Throw it where you'll stand.") },
				{ EDrillReason::JumpMistimed, LOCTEXT("D13Mistimed", "Jump with the blast, not after it. The lift is one instant.") },
			};
			D.Penalties.Add(Penalty(TEXT("Death"), LOCTEXT("D13Death", "Death"), 100));
			Out.Add(D.Id, D);
		}
	}

	/** Sandbox: D14-D17. */
	void AddSandboxDrills(TMap<FName, FDrillDefinition>& Out)
	{
		{
			FDrillDefinition D;
			D.Id = TEXT("D14");
			D.bLive = true;
			D.Name = LOCTEXT("D14Name", "Rockets");
			D.Teaches = LOCTEXT("D14Teaches", "Splash, leading a target, and keeping your distance");
			D.Goal = LOCTEXT("D14Goal", "The Rocket Launcher is the best weapon in the game - if you respect the splash. Including your own.");
			D.Par = 90.f;
			D.Steps =
			{
				Step(TEXT("Far"), TEXT("RocketFar"),
					LOCTEXT("D14FarK", "Pick up the Rockets - [{Interact}]. Fire at the far dummy's feet - [{Fire}]. Splash does the work."),
					LOCTEXT("D14FarP", "Pick up the Rockets - [D-Pad Up]. Fire at the far dummy's feet - [RT]. Splash does the work.")),
				Step(TEXT("Mover"), TEXT("RocketMover"),
					LOCTEXT("D14MoverK", "Lead the moving one - fire where it's going, at the ground it'll cross."),
					LOCTEXT("D14MoverP", "Lead the moving one - fire where it's going, at the ground it'll cross."),
					LOCTEXT("D14MoverWhy", "Two rockets in the launcher, four in reserve. Leave three seconds to reload.")),
				Step(TEXT("Close"), TEXT("RocketClose"),
					LOCTEXT("D14CloseK", "One right next to you - DON'T. Back up first, then fire."),
					LOCTEXT("D14CloseP", "One right next to you - DON'T. Back up first, then fire."),
					LOCTEXT("D14CloseWhy", "Your own rockets hurt you, and they will never launch you - that's grenades, not rockets.")),
			};
			D.Objectives =
			{
				Goal(TEXT("Far"), LOCTEXT("D14FarLine", "Far dummy"), 100),
				Goal(TEXT("Mover"), LOCTEXT("D14MoverLine", "Mover in two rockets or fewer"), 150),
				Goal(TEXT("Close"), LOCTEXT("D14CloseLine", "Close dummy without hurting yourself"), 150),
			};
			D.Penalties = { Penalty(TEXT("SelfDamage"), LOCTEXT("D14Self", "Hit yourself"), 25) };
			D.Feedback =
			{
				{ EDrillReason::RocketSelfHit, LOCTEXT("D14SelfHit", "Splash has no team - including you. Give a rocket 6 meters before you fire it.") },
				{ EDrillReason::DirectHitHabit, LOCTEXT("D14Direct", "Don't aim at the player - aim at the floor they're about to step on. The splash is the weapon.") },
			};
			Out.Add(D.Id, D);
		}
		{
			FDrillDefinition D;
			D.Id = TEXT("D15");
			D.bLive = true;
			D.Name = LOCTEXT("D15Name", "Rail Lance");
			D.Teaches = LOCTEXT("D15Teaches", "Full charge against early release, on three charges");
			D.Goal = LOCTEXT("D15Goal", "Hold the charge. A full Rail Lance bolt kills anything. A rushed one kills nothing.");
			D.Par = 90.f;
			D.Steps =
			{
				Step(TEXT("Charge"), TEXT("RailCharge"),
					LOCTEXT("D15ChargeK", "Pick up the Rail Lance - [{Interact}]. Now hold [{Fire}] and DON'T let go."),
					LOCTEXT("D15ChargeP", "Pick up the Rail Lance - [D-Pad Up]. Now hold [RT] and DON'T let go."),
					LOCTEXT("D15ChargeWhy", "Full charge takes 0.8 seconds. Your opponent can see the glow and hear the whine too.")),
				Step(TEXT("Release"), TEXT("RailKill"),
					LOCTEXT("D15ReleaseK", "Release at full charge - one bolt, one kill."),
					LOCTEXT("D15ReleaseP", "Release at full charge - one bolt, one kill.")),
				Step(TEXT("Mover"), TEXT("RailMover"),
					LOCTEXT("D15MoverK", "Now the moving one. Track it while you charge; release at full."),
					LOCTEXT("D15MoverP", "Now the moving one. Track it while you charge; release at full."),
					LOCTEXT("D15MoverWhy", "Three bolts per pickup, no reload. Save one bolt for the tap shot.")),
				Step(TEXT("Tap"), TEXT("RailTap"),
					LOCTEXT("D15TapK", "Tap-fire this one - press and release [{Fire}] instantly. See what a rushed bolt does."),
					LOCTEXT("D15TapP", "Tap-fire this one - tap [RT]. See what a rushed bolt does."),
					LOCTEXT("D15TapWhy", "A third of the damage: its shield nearly goes, and it lives. That's the difference.")),
			};
			D.Objectives =
			{
				Goal(TEXT("First"), LOCTEXT("D15First", "First target in one bolt"), 150),
				Goal(TEXT("Mover"), LOCTEXT("D15MoverLine", "Moving target in one bolt"), 200),
				Goal(TEXT("NoRefill"), LOCTEXT("D15NoRefill", "No refill needed"), 50),
			};
			D.Penalties =
			{
				Penalty(TEXT("EarlyRelease"), LOCTEXT("D15EarlyPenalty", "Released early"), 30),
				Penalty(TEXT("Refill"), LOCTEXT("D15Refill", "Took the refill"), 50),
				Penalty(TEXT("Death"), LOCTEXT("D15Death", "Death"), 100),
			};
			D.Feedback = { { EDrillReason::EarlyRelease, LOCTEXT("D15Early", "Released at {0}% - a partial bolt does a third of the damage. Hold for the full whine.") } };
			Out.Add(D.Id, D);
		}
		{
			FDrillDefinition D;
			D.Id = TEXT("D16");
			D.bLive = true;
			D.Name = LOCTEXT("D16Name", "Aegis Shield");
			D.Teaches = LOCTEXT("D16Teaches", "What the Aegis stops, what it doesn't, and its budget");
			D.Goal = LOCTEXT("D16Goal", "The Aegis is a wall you hold. It stops bullets cold - and it stops you shooting back.");
			D.Par = 90.f;
			D.Steps =
			{
				// Equipment is taken by touching it; there is no pick-up press.
				Step(TEXT("PickUp"), TEXT("HaveAegis"),
					LOCTEXT("D16PickUpK", "Walk over the Aegis to pick it up."),
					LOCTEXT("D16PickUpP", "Walk over the Aegis to pick it up.")),
				Step(TEXT("Bullets"), TEXT("ZoneBehindAegis"),
					LOCTEXT("D16BulletsK", "Hold [{Equipment}] to raise it. Walk to the amber zone - you can't fire like this."),
					LOCTEXT("D16BulletsP", "Hold [LT] to raise it. Walk to the amber zone - you can't fire like this."),
					LOCTEXT("D16BulletsWhy", "200 health or 6 seconds, whichever runs out first.")),
				Step(TEXT("Rockets"), TEXT("ZoneAlive"),
					LOCTEXT("D16RocketsK", "Rockets now. The Aegis does NOT stop these - strafe them, don't tank them."),
					LOCTEXT("D16RocketsP", "Rockets now. The Aegis does NOT stop these - strafe them, don't tank them."),
					LOCTEXT("D16RocketsWhy", "Same for grenades and melee. Bullets and Rail bolts only.")),
				Step(TEXT("Melee"), TEXT("KillTarget"),
					LOCTEXT("D16MeleeK", "A melee is coming. Drop the Aegis and fight - [{Melee}] when it's close."),
					LOCTEXT("D16MeleeP", "A melee is coming. Drop the Aegis and fight - [RB] when it's close.")),
			};
			D.Objectives =
			{
				Goal(TEXT("Bullets"), LOCTEXT("D16Phase1", "Zone reached with half the barrier left"), 150),
				Goal(TEXT("Rockets"), LOCTEXT("D16Phase2", "No rocket taken behind the barrier"), 150),
				Goal(TEXT("Melee"), LOCTEXT("D16Phase3", "Won the melee"), 100),
			};
			D.Penalties = { Penalty(TEXT("FiredRaised"), LOCTEXT("D16Fired", "Tried to fire while raised"), 5, 25),
				Penalty(TEXT("Death"), LOCTEXT("D16Death", "Death"), 100) };
			D.Feedback =
			{
				{ EDrillReason::TankedRocket, LOCTEXT("D16Tanked", "You held the wall up for a rocket. It goes straight through - drop it and move.") },
				{ EDrillReason::BarrierDrained, LOCTEXT("D16Drained", "The barrier died before the zone - 200 health or 6 seconds, whichever first. Raise it for the bursts, not the whole walk.") },
			};
			Out.Add(D.Id, D);
		}
		{
			FDrillDefinition D;
			D.Id = TEXT("D17");
			D.bLive = true;
			D.Name = LOCTEXT("D17Name", "Power Control");
			D.Teaches = LOCTEXT("D17Teaches", "Overshield and Active Camo, and contesting them");
			D.Goal = LOCTEXT("D17Goal", "Power-ups win games, and in a match nobody tells you when they respawn. Learn what they do - and what they cost.");
			D.Par = 120.f;
			D.TimeLimit = 240.f;
			D.Steps =
			{
				Step(TEXT("Overshield"), TEXT("HaveOvershield"),
					LOCTEXT("D17OverK", "The Overshield is up, under the hub. Hold [{Sprint}] and walk over it before the bot does."),
					LOCTEXT("D17OverP", "The Overshield is up, under the hub. Hold [L3] and walk over it before the bot does."),
					LOCTEXT("D17OverWhy", "That's +140 overshield. It drains away on its own - use it or lose it.")),
				Step(TEXT("Push"), TEXT("KillTarget"),
					LOCTEXT("D17PushK", "Push the bot while you're strong. Kill it."),
					LOCTEXT("D17PushP", "Push the bot while you're strong. Kill it.")),
				Step(TEXT("Camo"), TEXT("UnseenBehind"),
					LOCTEXT("D17CamoK", "Camo is up. Take it, then get behind the bot without being seen."),
					LOCTEXT("D17CamoP", "Camo is up. Take it, then get behind the bot without being seen."),
					LOCTEXT("D17CamoWhy", "Camo lasts 30 seconds. Move slowly or stand still to vanish. Moving fast or firing makes you shimmer.")),
				Step(TEXT("Assassinate"), TEXT("Assassinate"),
					LOCTEXT("D17MeleeK", "From behind, while it's unaware: one melee - [{Melee}]."),
					LOCTEXT("D17MeleeP", "From behind, while it's unaware: one melee - [RB].")),
			};
			D.Objectives =
			{
				Goal(TEXT("Contest"), LOCTEXT("D17Contest", "Beat the bot to the Overshield"), 100),
				Goal(TEXT("Push"), LOCTEXT("D17Push", "Kill with overshield left"), 100),
				Goal(TEXT("Unseen"), LOCTEXT("D17Unseen", "Arrived unseen"), 150),
				Goal(TEXT("Assassination"), LOCTEXT("D17Assassin", "Assassination"), 50),
			};
			D.Penalties = { Penalty(TEXT("Death"), LOCTEXT("D17Death", "Death"), 100) };
			D.Feedback =
			{
				{ EDrillReason::CamoSpotted, LOCTEXT("D17Spotted", "You shimmered - moving fast or firing breaks camo. Slow down under 60 speed to vanish, or freeze.") },
				{ EDrillReason::OvershieldWasted, LOCTEXT("D17Wasted", "The overshield drained while you waited. It's a pushing tool, not a savings account.") },
			};
			Out.Add(D.Id, D);
		}
	}

	/** Tracker, objectives, capstone: D18-D20. */
	void AddMatchPlayDrills(TMap<FName, FDrillDefinition>& Out)
	{
		{
			FDrillDefinition D;
			D.Id = TEXT("D18");
			D.bLive = true;
			D.Name = LOCTEXT("D18Name", "Tracker Discipline");
			D.Teaches = LOCTEXT("D18Teaches", "What the motion tracker shows, and crouch-walking past it");
			D.Goal = LOCTEXT("D18Goal", "Your tracker only sees movement. So does theirs. Crouch-walk and you're a ghost.");
			D.Par = 90.f;
			D.Grenades = 0;
			D.Steps =
			{
				Step(TEXT("Loud"), TEXT("CrossLane"),
					LOCTEXT("D18LoudK", "Cross the lane at a sprint - [{Sprint}]. Watch what happens."),
					LOCTEXT("D18LoudP", "Cross the lane at a sprint - [L3]. Watch what happens."),
					LOCTEXT("D18LoudWhy", "That's your tracker signature. Everyone in range sees it.")),
				Step(TEXT("Quiet"), TEXT("CrossLaneUnseen"),
					LOCTEXT("D18QuietK", "Now crouch-walk it: hold [{CrouchSlide}] and move. Under 300 speed, you're off the tracker."),
					LOCTEXT("D18QuietP", "Now crouch-walk it: hold [B] and move. Under 300 speed, you're off the tracker.")),
				Step(TEXT("Watch"), TEXT("HitCrosser"),
					LOCTEXT("D18WatchK", "Hold this zone. A bot is crossing - watch your tracker (bottom corner), and shoot it when it shows."),
					LOCTEXT("D18WatchP", "Hold this zone. A bot is crossing - watch your tracker (bottom corner), and shoot it when it shows."),
					LOCTEXT("D18WatchWhy", "Allies always show on the tracker. Enemies only when they move fast enough.")),
			};
			D.Objectives =
			{
				Goal(TEXT("Unseen"), LOCTEXT("D18Unseen", "Crossed unseen, first try"), 200),
				Goal(TEXT("Called"), LOCTEXT("D18Called", "Hit the first crossing"), 200),
			};
			D.Penalties = { Penalty(TEXT("Loud"), LOCTEXT("D18LoudPenalty", "Over 300 speed in the lane"), 25, 100) };
			D.Feedback =
			{
				{ EDrillReason::TrackerBlip, LOCTEXT("D18Blip", "You blipped at {0} speed - crouch-walk is 260, the tracker wakes at 300. Stay crouched the whole lane.") },
				{ EDrillReason::DidntWatchTracker, LOCTEXT("D18Didnt", "It crossed on your tracker for {0} s before you fired. The tracker is information - check it like a mirror.") },
			};
			D.Penalties.Add(Penalty(TEXT("Death"), LOCTEXT("D18Death", "Death"), 100));
			Out.Add(D.Id, D);
		}
		{
			FDrillDefinition D;
			D.Id = TEXT("D19");
			D.bLive = true;
			D.Name = LOCTEXT("D19Name", "Play the Objective");
			D.Teaches = LOCTEXT("D19Teaches", "Capture the Flag, King of the Hill and Oddball in miniature");
			D.Goal = LOCTEXT("D19Goal", "Kills don't win these modes. Take the flag home, hold the hill, run the ball.");
			D.Par = 150.f;
			D.TimeLimit = 300.f;
			D.Steps =
			{
				Step(TEXT("A1"), TEXT("TakeFlag"),
					LOCTEXT("D19A1K", "Run to their flag and walk over it to take it. Sprint - [{Sprint}]."),
					LOCTEXT("D19A1P", "Run to their flag and walk over it to take it. Sprint - [L3]."),
					LOCTEXT("D19A1Why", "Flag carriers get their Sidearm only, and run slower. Plan the route home.")),
				Step(TEXT("A2"), TEXT("FlagHome"),
					LOCTEXT("D19A2K", "Bring it to your flag stand."),
					LOCTEXT("D19A2P", "Bring it to your flag stand."),
					LOCTEXT("D19A2Why", "In a match your own flag must be home to score. In this drill, it is.")),
				Step(TEXT("B1"), TEXT("HoldHill"),
					LOCTEXT("D19B1K", "Stand in the hill. The clock only runs while ONLY your team is in it - clear the bot out."),
					LOCTEXT("D19B1P", "Stand in the hill. The clock only runs while ONLY your team is in it - clear the bot out.")),
				Step(TEXT("C1"), TEXT("TakeBall"),
					LOCTEXT("D19C1K", "Pick up the ball by walking over it. Everyone can see your marker."),
					LOCTEXT("D19C1P", "Pick up the ball by walking over it. Everyone can see your marker.")),
				Step(TEXT("C2"), TEXT("HoldBall"),
					LOCTEXT("D19C2K", "Hold it for 15 seconds. Your melee is your weapon - [{Melee}]. Run, don't fight."),
					LOCTEXT("D19C2P", "Hold it for 15 seconds. Your melee is your weapon - [RB]. Run, don't fight.")),
			};
			D.Objectives =
			{
				Goal(TEXT("Flag"), LOCTEXT("D19Flag", "Flag home without a drop"), 150),
				Goal(TEXT("Hill"), LOCTEXT("D19Hill", "Hill held; pushed the bot out"), 150),
				Goal(TEXT("Ball"), LOCTEXT("D19Ball", "Ball never dropped"), 100),
			};
			D.Penalties = { Penalty(TEXT("Death"), LOCTEXT("D19Death", "Death"), 50) };
			D.Feedback =
			{
				{ EDrillReason::FlagRoute, LOCTEXT("D19Route", "Shortest route home, every time - you're slow and out-gunned. Learn Keel's two lanes.") },
				{ EDrillReason::HillContested, LOCTEXT("D19Contested", "Standing in a contested hill scores nothing. Clear it first, then hold.") },
			};
			Out.Add(D.Id, D);
		}
		{
			FDrillDefinition D;
			D.Id = TEXT("D20");
			D.bLive = true;
			D.Name = LOCTEXT("D20Name", "Capstone Duel");
			D.Teaches = LOCTEXT("D20Teaches", "Everything, under pressure");
			D.Goal = LOCTEXT("D20Goal", "Three duels: Easy, Normal, Heroic. Everything you've learned is legal. Win two to pass.");
			D.Par = 180.f;
			D.Steps =
			{
				Step(TEXT("Easy"), TEXT("Duel"),
					LOCTEXT("D20EasyK", "No prompts now. Fight."),
					LOCTEXT("D20EasyP", "No prompts now. Fight.")),
				Step(TEXT("Normal"), TEXT("Duel"),
					LOCTEXT("D20NormalK", "Next: Normal."),
					LOCTEXT("D20NormalP", "Next: Normal.")),
				Step(TEXT("Heroic"), TEXT("Duel"),
					LOCTEXT("D20HeroicK", "Next: Heroic."),
					LOCTEXT("D20HeroicP", "Next: Heroic.")),
			};
			// Design budget lines: wins 100/150/250, vitals 100, map use 100 (700 in all). Wins are scaled to 40/60/100 so the
			// table is 400 and the harder duel is still worth the most.
			D.Objectives =
			{
				Goal(TEXT("WinEasy"), LOCTEXT("D20WinEasy", "Won the Easy duel"), 40),
				Goal(TEXT("WinNormal"), LOCTEXT("D20WinNormal", "Won the Normal duel"), 60),
				Goal(TEXT("WinHeroic"), LOCTEXT("D20WinHeroic", "Won the Heroic duel"), 100),
				Goal(TEXT("Vitals"), LOCTEXT("D20Vitals", "Shield and health left at each win"), 100),
				Goal(TEXT("UsedMap"), LOCTEXT("D20Map", "Used the map: a power weapon or power-up kill"), 100),
			};
			D.Feedback =
			{
				{ EDrillReason::DiedRecharging, LOCTEXT("D20Recharge", "Vent or vanish - don't stand in the open at half shield.") },
				{ EDrillReason::StoodStill, LOCTEXT("D20Still", "You were hit standing still. Strafe between bursts.") },
				{ EDrillReason::ReloadedMidFight, LOCTEXT("D20Reload", "You were caught reloading. Swap first; reload when it's safe.") },
			};
			D.ThreeStarRule = LOCTEXT("D20ThreeStars", "Three stars: win all three duels.");
			Out.Add(D.Id, D);
		}
	}

	TArray<FDrillDefinition> BuildAll()
	{
		TMap<FName, FDrillDefinition> ById;
		AddMovementAndShieldDrills(ById);
		AddCombatDrills(ById);
		AddSandboxDrills(ById);
		AddMatchPlayDrills(ById);

		// Teaching order is the number in the id; build order (the groups above) is not the same thing.
		TArray<FDrillDefinition> Drills;
		FName Previous;
		for (int32 Number = 1; Number <= ById.Num(); ++Number)
		{
			const FName Id(*FString::Printf(TEXT("D%02d"), Number));
			if (FDrillDefinition* Definition = ById.Find(Id))
			{
				Definition->Prerequisite = Previous;
				Definition->StartAnchor = FName(*(Id.ToString() + TEXT(".Start")));
				Drills.Add(*Definition);
				Previous = Id;
			}
		}
		return Drills;
	}

	// ---- Anchors ----

	enum class EQuery : uint8
	{
		/** Point is the spot. */
		Pinned,
		/** The layout's own spot of this kind nearest Point. */
		Spawn,
		RampTop,
		RampFoot,
		Powerup,
		FlagStand,
		Hill,
		Ball
	};

	struct FAnchorRow
	{
		const TCHAR* Name;
		EQuery Query;
		FVector Point;
		float Yaw;
	};

	/** How far the layout's item locations sit above the floor they belong to. */
	constexpr double PickupHeight = 70.0;
	constexpr double ObjectiveHeight = 90.0;
	constexpr double HillHeight = 220.0;

	/**
	 * KeelDrillAnchors: -X half, feet height, map-local. Read off the layout data (ShieldbreakMapsData.cpp, BuildKeel).
	 * Heights and sight lines need the in-game anchor checks in both orientations.
	 */
	const FAnchorRow KeelDrillAnchors[] =
	{
		// Base floor, up to the overwatch, back down through the side door onto the cover block, down the trench ramp.
		{ TEXT("D01.Start"), EQuery::Spawn, FVector(-4650.0, 1750.0, 350.0), -15.f },
		{ TEXT("D01.Gate1"), EQuery::Pinned, FVector(-4080.0, 1600.0, 350.0), -15.f },
		{ TEXT("D01.Gate2"), EQuery::Pinned, FVector(-4930.0, 1250.0, 700.0), 180.f },
		{ TEXT("D01.Gate3"), EQuery::Pinned, FVector(-3250.0, 1450.0, 480.0), 0.f },
		{ TEXT("D01.Gate4"), EQuery::Pinned, FVector(-350.0, 1250.0, 0.0), 0.f },

		// The high north catwalk: 6400 long and flat. The Rail Lance spawns at its middle (X 0).
		{ TEXT("D02.Start"), EQuery::Pinned, FVector(-3000.0, 3300.0, 650.0), 0.f },
		{ TEXT("D02.Target"), EQuery::Pinned, FVector(-1800.0, 3300.0, 650.0), 180.f },
		// One slide covers about 1100, so the gates are 260 apart, in as much of a curve as a slide can steer.
		{ TEXT("D03.Start"), EQuery::Pinned, FVector(-3000.0, 3200.0, 650.0), 0.f },
		{ TEXT("D03.Gate1"), EQuery::Pinned, FVector(-2000.0, 3200.0, 650.0), 0.f },
		{ TEXT("D03.Gate2"), EQuery::Pinned, FVector(-1740.0, 3245.0, 650.0), 0.f },
		{ TEXT("D03.Gate3"), EQuery::Pinned, FVector(-1480.0, 3320.0, 650.0), 0.f },
		{ TEXT("D03.Finish"), EQuery::Pinned, FVector(-1200.0, 3340.0, 650.0), 0.f },

		{ TEXT("D04.Start"), EQuery::Pinned, FVector(-2300.0, 1250.0, 350.0), 0.f },
		{ TEXT("D04.RampTop"), EQuery::RampTop, FVector(-1300.0, 1250.0, 350.0), 0.f },
		{ TEXT("D04.RampFoot"), EQuery::RampFoot, FVector(-500.0, 1250.0, 0.0), 0.f },
		// On the deck across the trench. The rings and the landing zone are measured from the ramp in the drill's rules.
		{ TEXT("D04.Finish"), EQuery::Pinned, FVector(1450.0, 1250.0, 350.0), 0.f },

		// A uses the side of the overwatch ramp, 280 up here. The estimated foot apex is 258 standing and
		// 292 with an air tuck. Check 9 drives both jumps from this line. B is the overwatch itself, 350 up.
		{ TEXT("D05.Start"), EQuery::Pinned, FVector(-4660.0, 1820.0, 350.0), -90.f },
		{ TEXT("D05.LedgeA"), EQuery::Pinned, FVector(-4660.0, 1310.0, 630.0), -90.f },
		{ TEXT("D05.StartB"), EQuery::Pinned, FVector(-4650.0, 0.0, 350.0), 180.f },
		{ TEXT("D05.LedgeB"), EQuery::Pinned, FVector(-4930.0, 0.0, 700.0), 180.f },

		{ TEXT("D06.Start"), EQuery::Pinned, FVector(-2550.0, 0.0, 350.0), 0.f },
		{ TEXT("D06.Bot"), EQuery::Pinned, FVector(-1450.0, 0.0, 350.0), 180.f },
		{ TEXT("D06.CoverNorth"), EQuery::Pinned, FVector(-2550.0, 1000.0, 350.0), 0.f },
		{ TEXT("D06.CoverSouth"), EQuery::Pinned, FVector(-2550.0, -1000.0, 350.0), 0.f },

		{ TEXT("D07.Start"), EQuery::Pinned, FVector(-4750.0, -2850.0, 350.0), 0.f },

		{ TEXT("D08.Start"), EQuery::Pinned, FVector(-3000.0, 3300.0, 650.0), 0.f },
		{ TEXT("D08.Partner"), EQuery::Pinned, FVector(-2700.0, 3300.0, 650.0), 180.f },

		{ TEXT("D09.Start"), EQuery::Pinned, FVector(-3000.0, 3300.0, 650.0), 0.f },
		{ TEXT("D09.DummyA"), EQuery::Pinned, FVector(-2750.0, 3300.0, 650.0), 180.f },
		{ TEXT("D09.DummyB"), EQuery::Pinned, FVector(-2400.0, 3300.0, 650.0), 0.f },

		{ TEXT("D10.Start"), EQuery::Pinned, FVector(-3000.0, 3300.0, 650.0), 0.f },
		{ TEXT("D10.Target"), EQuery::Pinned, FVector(-2000.0, 3300.0, 650.0), 180.f },

		// About 10000 long: across the lower floor from one base's rear platform to the other, through both side doors.
		{ TEXT("D11.Start"), EQuery::Pinned, FVector(-5050.0, 1800.0, 350.0), 0.f },
		{ TEXT("D11.Pickup"), EQuery::Pinned, FVector(-4920.0, 1800.0, 350.0), 0.f },
		{ TEXT("D11.Near"), EQuery::Pinned, FVector(-3300.0, 1740.0, 350.0), 180.f },
		{ TEXT("D11.Mid"), EQuery::Pinned, FVector(-1500.0, 1860.0, 350.0), 180.f },
		{ TEXT("D11.Far"), EQuery::Pinned, FVector(5050.0, 1800.0, 350.0), 180.f },

		{ TEXT("D12.Start"), EQuery::Pinned, FVector(-3650.0, 0.0, 350.0), 0.f },
		{ TEXT("D12.Open"), EQuery::Pinned, FVector(-2450.0, 900.0, 350.0), 180.f },
		{ TEXT("D12.PairA"), EQuery::Pinned, FVector(-2550.0, -90.0, 350.0), 180.f },
		{ TEXT("D12.PairB"), EQuery::Pinned, FVector(-2550.0, 90.0, 350.0), 180.f },

		{ TEXT("D12.Bank"), EQuery::Pinned, FVector(-1620.0, -1750.0, 350.0), 180.f },

		{ TEXT("D13.Witness"), EQuery::Pinned, FVector(375.0, 3300.0, 650.0), -90.f },
		{ TEXT("D13.Start"), EQuery::Pinned, FVector(0.0, 2810.0, 0.0), 90.f },
		{ TEXT("D13.Ledge"), EQuery::Pinned, FVector(0.0, 3220.0, 650.0), 90.f },

		{ TEXT("D14.Start"), EQuery::Pinned, FVector(-3000.0, 3300.0, 650.0), 0.f },
		{ TEXT("D14.Far"), EQuery::Pinned, FVector(-1000.0, 3300.0, 650.0), 180.f },
		{ TEXT("D14.Mover"), EQuery::Pinned, FVector(-500.0, 3300.0, 650.0), 180.f },
		{ TEXT("D14.Close"), EQuery::Pinned, FVector(-2600.0, 3300.0, 650.0), 180.f },

		{ TEXT("D15.Start"), EQuery::Pinned, FVector(-3000.0, 3300.0, 650.0), 0.f },
		{ TEXT("D15.First"), EQuery::Pinned, FVector(-1200.0, 3300.0, 650.0), 180.f },
		{ TEXT("D15.Mover"), EQuery::Pinned, FVector(-800.0, 3300.0, 650.0), 180.f },

		// Room to step sideways out of the splash, between base cover and the tall blocks.
		{ TEXT("D16.Start"), EQuery::Pinned, FVector(-2600.0, -1000.0, 350.0), 90.f },
		{ TEXT("D16.Zone"), EQuery::Pinned, FVector(-2600.0, 200.0, 350.0), 90.f },
		{ TEXT("D16.Shooter"), EQuery::Pinned, FVector(-2600.0, 500.0, 350.0), -90.f },

		{ TEXT("D17.Start"), EQuery::Pinned, FVector(-550.0, -300.0, 0.0), 30.f },
		{ TEXT("D17.Bot"), EQuery::Pinned, FVector(550.0, 300.0, 0.0), -150.f },
		{ TEXT("D17.Overshield"), EQuery::Powerup, FVector(0.0, 0.0, 70.0), 0.f },
		{ TEXT("D17.Camo"), EQuery::Powerup, FVector(0.0, -2800.0, 70.0), 0.f },
		{ TEXT("D17.Guard"), EQuery::Pinned, FVector(0.0, -600.0, 0.0), 180.f },
		{ TEXT("D17.Behind"), EQuery::Pinned, FVector(575.0, -600.0, 0.0), 180.f },

		{ TEXT("D18.Start"), EQuery::Pinned, FVector(-2650.0, -1000.0, 350.0), 90.f },
		{ TEXT("D18.End"), EQuery::Pinned, FVector(-2650.0, 1000.0, 350.0), 90.f },
		{ TEXT("D18.Sentry"), EQuery::Pinned, FVector(-3550.0, 650.0, 350.0), -35.f },
		{ TEXT("D18.From"), EQuery::Pinned, FVector(-3610.0, -1100.0, 350.0), 90.f },
		{ TEXT("D18.To"), EQuery::Pinned, FVector(-3610.0, 1100.0, 350.0), 90.f },

		{ TEXT("D19.Start"), EQuery::Pinned, FVector(-4250.0, 0.0, 350.0), 0.f },
		{ TEXT("D19.HomeFlag"), EQuery::FlagStand, FVector(-4400.0, 0.0, 440.0), 0.f },
		{ TEXT("D19.EnemyFlag"), EQuery::FlagStand, FVector(4400.0, 0.0, 440.0), 180.f },
		{ TEXT("D19.HillStart"), EQuery::Pinned, FVector(-560.0, 0.0, 650.0), 0.f },
		{ TEXT("D19.HillBot"), EQuery::Pinned, FVector(560.0, 0.0, 650.0), 180.f },
		{ TEXT("D19.BallStart"), EQuery::Pinned, FVector(0.0, 530.0, 0.0), 90.f },
		{ TEXT("D19.BallBot"), EQuery::Pinned, FVector(1450.0, 1250.0, 350.0), 180.f },
		{ TEXT("D19.Hill"), EQuery::Hill, FVector(0.0, 0.0, 870.0), 0.f },
		{ TEXT("D19.Ball"), EQuery::Ball, FVector(0.0, 1000.0, 90.0), 0.f },

		{ TEXT("D20.Start"), EQuery::Pinned, FVector(-1550.0, 0.0, 350.0), 0.f },
		{ TEXT("D20.Bot"), EQuery::Pinned, FVector(1550.0, 0.0, 350.0), 180.f },
	};

	/** Keeps Candidate if it is nearer Point than the best so far. */
	void TakeNearest(const FVector& Point, const FVector& Candidate, const FVector& Feet, double& BestDistance, FVector& OutFeet)
	{
		const double Distance = FVector::DistSquared(Point, Candidate);
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			OutFeet = Feet;
		}
	}
}

const TArray<FDrillDefinition>& ShieldbreakDrillCatalog::All()
{
	static const TArray<FDrillDefinition> Drills = ShieldbreakDrillCatalogPrivate::BuildAll();
	return Drills;
}

const FDrillDefinition* ShieldbreakDrillCatalog::Find(FName DrillId)
{
	return All().FindByPredicate([DrillId](const FDrillDefinition& Drill) { return Drill.Id == DrillId; });
}

FName ShieldbreakDrillCatalog::Next(FName DrillId)
{
	const TArray<FDrillDefinition>& Drills = All();
	const int32 Index = Drills.IndexOfByPredicate([DrillId](const FDrillDefinition& Drill) { return Drill.Id == DrillId; });
	return Index != INDEX_NONE && Drills.IsValidIndex(Index + 1) ? Drills[Index + 1].Id : FName();
}

bool ShieldbreakDrillCatalog::IsLive(FName DrillId)
{
	const FDrillDefinition* Drill = Find(DrillId);
	return Drill && Drill->bLive;
}

FName ShieldbreakDrillCatalog::GetMapId()
{
	return FName(TEXT("Keel"));
}

FString ShieldbreakDrillCatalog::BuildTravelOptions(FName DrillId)
{
	return FString::Printf(TEXT("Map=%s?Mode=Slayer?Teams=1?Bots=0?Drill=%s?Practice=1"), *GetMapId().ToString(), *DrillId.ToString());
}

void ShieldbreakDrillCatalog::GetTokens(const FString& PromptText, TArray<FName>& OutTokens)
{
	OutTokens.Reset();
	int32 Open = INDEX_NONE;
	for (int32 Index = 0; Index < PromptText.Len(); ++Index)
	{
		if (PromptText[Index] == TEXT('{'))
		{
			Open = Index;
		}
		else if (PromptText[Index] == TEXT('}') && Open != INDEX_NONE)
		{
			OutTokens.Add(FName(*PromptText.Mid(Open + 1, Index - Open - 1)));
			Open = INDEX_NONE;
		}
	}
}

void ShieldbreakDrillCatalog::GetAnchorNames(TArray<FName>& OutNames)
{
	OutNames.Reset();
	for (const ShieldbreakDrillCatalogPrivate::FAnchorRow& Row : ShieldbreakDrillCatalogPrivate::KeelDrillAnchors)
	{
		OutNames.Add(FName(Row.Name));
	}
}

bool ShieldbreakDrillCatalog::ResolveAnchor(const FShieldbreakMapLayout& Layout, FName AnchorName, bool bMirror, FDrillAnchorSet& OutAnchor)
{
	using namespace ShieldbreakDrillCatalogPrivate;

	const FAnchorRow* Row = nullptr;
	for (const FAnchorRow& Candidate : KeelDrillAnchors)
	{
		if (AnchorName == FName(Candidate.Name))
		{
			Row = &Candidate;
			break;
		}
	}
	if (!Row)
	{
		return false;
	}

	double Best = TNumericLimits<double>::Max();
	FVector Feet = Row->Point;
	switch (Row->Query)
	{
	case EQuery::Pinned:
		Best = 0.0;
		break;
	case EQuery::Spawn:
		for (const FVector& Spawn : Layout.Spawns)
		{
			TakeNearest(Row->Point, Spawn, Spawn, Best, Feet);
		}
		break;
	case EQuery::RampTop:
	case EQuery::RampFoot:
		for (const FShieldbreakMapRamp& Ramp : Layout.Ramps)
		{
			const bool bStartIsTop = Ramp.Start.Z > Ramp.End.Z;
			const FVector& End = (Row->Query == EQuery::RampTop) == bStartIsTop ? Ramp.Start : Ramp.End;
			TakeNearest(Row->Point, End, End, Best, Feet);
		}
		break;
	case EQuery::Powerup:
		for (const FShieldbreakMapPowerup& Powerup : Layout.Powerups)
		{
			TakeNearest(Row->Point, Powerup.Location, Powerup.Location - FVector(0.0, 0.0, PickupHeight), Best, Feet);
		}
		break;
	case EQuery::FlagStand:
		for (const FVector& Flag : Layout.FlagLocations)
		{
			TakeNearest(Row->Point, Flag, Flag - FVector(0.0, 0.0, ObjectiveHeight), Best, Feet);
		}
		break;
	case EQuery::Hill:
		for (const FVector& Hill : Layout.HillLocations)
		{
			TakeNearest(Row->Point, Hill, Hill - FVector(0.0, 0.0, HillHeight), Best, Feet);
		}
		break;
	case EQuery::Ball:
		TakeNearest(Row->Point, Layout.BallLocation, Layout.BallLocation - FVector(0.0, 0.0, ObjectiveHeight), Best, Feet);
		break;
	}
	if (Best == TNumericLimits<double>::Max())
	{
		return false;
	}

	OutAnchor.AnchorName = AnchorName;
	OutAnchor.Location = bMirror ? FVector(-Feet.X, Feet.Y, Feet.Z) : Feet;
	OutAnchor.Yaw = FRotator::NormalizeAxis(bMirror ? 180.f - Row->Yaw : Row->Yaw);
	return true;
}

int32 ShieldbreakDrillCatalog::GetPenaltyTotal(const FDrillPenaltyLine& Line, int32 Count)
{
	const int32 Total = Line.Points * FMath::Max(0, Count);
	return Line.MaxTotal > 0 ? FMath::Min(Total, Line.MaxTotal) : Total;
}

FDrillScoreBreakdown ShieldbreakDrillCatalog::ComputeScore(const FDrillDefinition& Drill, int32 StepsCompleted, float TimeSeconds,
	const TMap<FName, int32>& ObjectivePoints, const TMap<FName, int32>& PenaltyCounts)
{
	FDrillScoreBreakdown Result;

	const int32 Required = FMath::Max(1, Drill.GetTotalSteps());
	Result.Completion = FMath::RoundToInt(static_cast<float>(CompletionPoints) * FMath::Clamp(StepsCompleted, 0, Required) / Required);

	for (const FDrillObjectiveLine& Line : Drill.Objectives)
	{
		if (const int32* Points = ObjectivePoints.Find(Line.Id))
		{
			Result.Objective += FMath::Clamp(*Points, 0, Line.MaxPoints);
		}
	}
	Result.Objective = FMath::Min(Result.Objective, ObjectiveBudget);

	const float Par = FMath::Max(1.f, Drill.Par);
	Result.TimeBonus = FMath::RoundToInt(MaxTimeBonus * FMath::Clamp((2.f * Par - TimeSeconds) / Par, 0.f, 1.f));

	for (const FDrillPenaltyLine& Line : Drill.Penalties)
	{
		if (const int32* Count = PenaltyCounts.Find(Line.Id))
		{
			Result.Penalties += GetPenaltyTotal(Line, *Count);
		}
	}

	Result.Total = FMath::Clamp(Result.Completion + Result.Objective + Result.TimeBonus - Result.Penalties, 0, MaxScore);
	return Result;
}

int32 ShieldbreakDrillCatalog::ComputeStars(bool bPassed, int32 Score, bool bThreeStarRuleMet)
{
	if (!bPassed)
	{
		return 0;
	}
	if (Score >= ThreeStarScore && bThreeStarRuleMet)
	{
		return 3;
	}
	return Score >= TwoStarScore ? 2 : 1;
}

#undef LOCTEXT_NAMESPACE
