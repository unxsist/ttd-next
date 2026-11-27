// Step 2b (ui-age): saving on screen (the notes of step 2b-first-age sections 2 "Saving", 6 and 7). The screen of saves:
// every save a card (a small picture of the map at that time, the age, the hours played, when), to load, to save by
// hand into a slot, to delete with one confirmation; and a quiet mark in a corner when the game saves itself or
// Ctrl+S saves. The files, the autosave and the saving itself are game-age's (WbChain.h: Saves(), save_slot_<n>,
// load_<id>, save_delete_<id>, save_quick); this is only the screen.
// Drawn by FWbPanels::SaveScreen() (Ui/WbSaveUi.cpp), once a frame over the title or the game.
#pragma once

#include "CoreMinimal.h"

class UWbGame;
struct FKey;

struct FWbSaveUi
{
	/** The screen is up. */
	static bool IsOpen();
	/** bSaving: to save by hand into a slot; else to load (the title, the Esc menu). */
	static void Open(bool bSaving);
	static void Close(UWbGame* Game);
	/** The screen's action ids (saves_save, saves_load / menu_load, saves_close, saves_pick_<i>, saves_ask_delete_<i>,
	 *  saves_yes, saves_no; scripts: saves_standin_<n>); true when Id was one. Asked from UWbGame::Action. */
	static bool Action(UWbGame* Game, const FString& Id);
	/** Ctrl+Shift+S opens it to save into a chosen slot (Ctrl+S alone is game-age's quick save); while it is up Esc
	 *  steps back (a question first, then the screen) and Enter says yes to a question. True when the key was taken.
	 *  Asked from UWbGame::OnKey. */
	static bool Key(UWbGame* Game, const FKey& K, bool bCtrl, bool bShift);
	/** s3c-track-d (scripts): the slot a question is asked about (-1 none), and whether it is a delete. */
	static int32 Asking(bool* bDelete = nullptr);
	/** The wheel over the screen (rows of cards). */
	static void Wheel(float Delta);
};
