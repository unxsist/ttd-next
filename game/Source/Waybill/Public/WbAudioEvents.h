// The doors into the sound from the rest of the game: one call where a thing happens.
//
// The interface calls WbAudio::Ui() (and Hover() for the button under the pointer), the railway
// hands over the simulation's events as it drains them (SimEvent), the settings screen sets the
// buses (SetVolume). All of it is game thread and cheap: the calls only queue; AWbAudio (WbAudio.h)
// takes the queue once a frame. Without an AWbAudio in the world the calls do nothing.
#pragma once

#include "CoreMinimal.h"

/** The interface's sounds (docs/audio.md says what each is). */
enum class EWbSound : uint8 { Hover, Click, Open, Close, Tool, Confirm, Warn, News, Money, Tick };

/** The settings' buses. Names in the tune file and settings: audio.master, audio.effects, audio.ambience, audio.interface, audio.music. */
enum class EWbAudioBus : uint8 { Master, Effects, Ambience, Interface, Music };

/** What the life system tells the ear about one of its figures (AWbLife::GetSoundSources). */
enum class EWbLifeSound : uint8 { Stand, Walk, Talk, Work, Smith, Cattle, Sheep, Horse, Dog, Duck, Hen, Flock, Cart };

struct FWbLifeSound
{
	FVector Pos = FVector::ZeroVector;    // map metres, at its feet (a flock: in the air)
	EWbLifeSound What = EWbLifeSound::Stand;
	float Speed = 0.0f;                   // m/s
	float Scare = 0.0f;                   // a flock: how startled it is (0..1)
	double Rolled = 0.0;                  // a cart: metres its wheels have rolled
	uint32 Key = 0;                       // stable for as long as the figure lives
};

namespace WbAudio
{
	WAYBILL_API void Ui(EWbSound Sound);
	/** The button under the pointer, every frame it is there: a soft tick when the pointer comes onto a new one. */
	WAYBILL_API void Hover(uint32 Id);
	/** The simulation's events as the railway drains them (wb::Event: type, a, b, value). */
	WAYBILL_API void SimEvent(uint8 Type, uint32 A, uint32 B, int64 Value);
	/** 0..1 (1 = the mix as tuned). Kept until changed; the interface calls it from its settings. */
	WAYBILL_API void SetVolume(EWbAudioBus Bus, float Volume);
	WAYBILL_API float GetVolume(EWbAudioBus Bus);
	/**
	 * audio (night 4), for `space`: What 0 = the countdown begins (a beep a second for ten seconds, a long tone at zero,
	 * from mission control: heard wherever the camera is); 1 = ignition at MapPos (map metres): the launch's roar, placed
	 * there and heard late by the distance (sound's speed, about 2.9 s a kilometre), dulled far off.
	 */
	WAYBILL_API void Space(uint8 What, const FVector& MapPos);
}
