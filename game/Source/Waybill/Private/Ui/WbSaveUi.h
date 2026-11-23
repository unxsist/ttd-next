// Step 2b (ui-age): saving on screen (the notes of step 2b-first-age sections 2 "Saving", 6 and 7). The screen of saves:
// every save a card (a small picture of the map at that time, the age, the hours played, when), to load, to save by
// hand into a slot (Ctrl+S), to delete with one confirmation; and a quiet mark in a corner while the game saves
// itself. The files, the autosave and the saving itself are game-age's (WbChain.h); this is only the screen.
// Drawn by FWbPanels::SaveScreen() (Ui/WbSaveUi.cpp), once a frame over the title or the game.
#pragma once

#include "CoreMinimal.h"

class UWbGame;
struct FKey;

struct FWbSaveUi
{
	/** The screen is up. */
	static bool IsOpen();
	/** bSaving: to save by hand (Ctrl+S in play); else to load (the title, the Esc menu). */
	static void Open(bool bSaving);
	static void Close();
	/** The screen's action ids (save_screen, menu_load, load_screen, save_close, save_pick_<slot>, save_new,
	 *  save_delete_<slot>, save_yes, save_no); true when Id was one. Asked from UWbGame::Action. */
	static bool Action(UWbGame* Game, const FString& Id);
	/** Ctrl+S opens it to save; while it is up Esc steps back (a confirmation first, then the screen) and Enter says
	 *  yes to a confirmation. True when the key was taken. Asked from UWbGame::OnKey. */
	static bool Key(UWbGame* Game, const FKey& K, bool bCtrl);
	/** The wheel over the screen (rows of cards). */
	static void Wheel(float Delta);
};
