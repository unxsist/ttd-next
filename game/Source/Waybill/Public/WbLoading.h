// The loading curtain's state, shared by whoever loads (the world's systems, the map makers) and the interface
// that draws it. Quality pass, interface with perf-cpu: the window keeps answering Windows and the screen keeps
// moving while a world is made; never black, never "not responding".
//
//   FWbLoading::Begin(TEXT("Marlvale, spring 1905"));      // the interface does this when it starts a load
//   FWbLoading::Step(TEXT("Laying the ground"), 0.35f);     // any thread: the stage and the share of the whole load done
//   FWbLoading::Pump();                                      // in a stretch that blocks the game thread: keeps the window answering
//   FWbLoading::End();                                       // the world is ready to be seen (after the PSO precache)
//
// Two pictures show it: before and during the level's load (OpenLevel, BeginPlay) a Slate screen that the movie
// player draws on its own thread (Ui/WbUiLoading.cpp), so it moves even while the game thread is blocked; after that
// the interface's curtain, drawn every frame over the world until End().
#pragma once

#include "CoreMinimal.h"

struct WAYBILL_API FWbLoading
{
	/** A load starts: what is coming ("Marlvale, spring 1905"), an optional caption ("MAKING THE COUNTY") and a picture
	 *  to show behind it (a JPG or PNG on disk: the saved game's picture; empty: none). Game thread. */
	static void Begin(const FString& What, const FString& Caption = FString(), const FString& Picture = FString());
	/** The stage under way and the share of the whole load done (0..1; never goes back). Any thread. */
	static void Step(const TCHAR* Stage, float Fraction);
	/** Keeps the window answering Windows during a stretch that blocks the game thread: pumps its messages at most
	 *  every 100 ms. Does nothing off the game thread or when no load is under way. */
	static void Pump();
	/** The world is ready to be seen. Any thread. */
	static void End();
	/** True between Begin and End. Systems may take bigger time slices while it is up (never blocking over 100 ms). */
	static bool IsActive();

	struct FView
	{
		bool bActive = false;
		FString What, Caption, Stage, Picture;
		float Fraction = 0.0f;
		double Since = 0.0;       // FPlatformTime::Seconds() at Begin
		double StepAt = 0.0;      // at the last Step
		uint32 Serial = 0;        // one per Begin
		bool bStepped = false;    // a Step was reported since Begin (the world reports its own stages)
	};
	/** A copy of the state, for the screens. Any thread. */
	static FView Read();

	/** The loading picture of the era a year falls in (Content/Ui/Loading/loading_<era>.jpg, GPT image), for a new game. */
	static FString EraPicture(int32 Year);

	/** The interface: put the movie player's screen up for the level load that follows (before OpenLevel), and once at
	 *  start for the first map. Ui/WbUiLoading.cpp. */
	static void SetupScreen();
};
