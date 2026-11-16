// The sound of the world: a small mixer and synthesiser of its own, in plain C++.
//
// No engine code in here on purpose: the same files are compiled into the game (where the audio
// device pulls Render() on its own thread, or a capture calls it once a frame and writes a WAV that
// stays in step with the recorded picture) and into tools/audio/ on the small machine, where scenarios are
// rendered to files and measured without a GPU (docs/audio.md).
//
// The game thread describes the frame (Begin ... Commit): where the ear is, every train near it,
// the loops that should be playing (wind, birds, water, a cart's wheels), the one-shots that
// happened (a cow, an anvil strike, a click). The audio side owns everything that moves faster
// than a frame: the exhaust beats locked to the driving wheels, every axle over every rail joint,
// distance, Doppler (each train is heard through a delay line as long as the way the sound
// travels), air absorption, a reverb for the valley, the buses, the muffle while paused and a
// limiter that keeps the sum clean.
//
// Coordinates are map metres (x east, y north, z up), as everywhere in the presentation.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace wba
{
	constexpr int kRate = 48000;
	constexpr int kBlock = 64;            // parameters move once per block (1.3 ms)

	struct V3
	{
		double x = 0.0, y = 0.0, z = 0.0;
		V3() = default;
		V3(double ax, double ay, double az) : x(ax), y(ay), z(az) {}
	};
	inline V3 operator+(const V3& a, const V3& b) { return V3(a.x + b.x, a.y + b.y, a.z + b.z); }
	inline V3 operator-(const V3& a, const V3& b) { return V3(a.x - b.x, a.y - b.y, a.z - b.z); }
	inline V3 operator*(const V3& a, double s) { return V3(a.x * s, a.y * s, a.z * s); }
	inline double Dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
	double Len(const V3& a);

	enum class Bus : uint8_t { Effects = 0, Ambience = 1, Ui = 2, Music = 3 };
	constexpr int kBuses = 4;

	/** Interface sounds: small, crisp, quiet, era-neutral. */
	enum class UiSound : uint8_t { Hover, Click, Open, Close, Tool, Confirm, Warn, News, Money, Tick, Count };

	/** What a train runs on, as it changes how the wheels sound. */
	enum class Deck : uint8_t { Ground = 0, Stone = 1, Girder = 2, Tunnel = 3 };

	/** The core's wb::TrainState, mirrored (no core types here). */
	enum class TrainState : uint8_t { Limbo = 0, Idle = 1, Running = 2, Braking = 3, Dwelling = 4, Starting = 5, Blocked = 6, NoRoute = 7, InDepot = 8, Turning = 9 };

	struct Listener
	{
		V3 pos;
		V3 vel;                       // metres a second (the camera's own motion, for smooth distances)
		V3 right = V3(1, 0, 0);
		V3 fwd = V3(0, 1, 0);
	};

	/** A train as the ear needs it, once a frame. */
	struct TrainIn
	{
		uint32_t id = 0;
		V3 head, tail;                // the front of the train and its rear, at rail top
		V3 loco;                      // the engine's cylinders and chimney (where the exhaust is)
		V3 dir = V3(0, 1, 0);         // unit: the way the engine faces
		double speed = 0.0;           // m/s, never negative
		double accel = 0.0;           // m/s^2, smoothed
		double rolled = 0.0;          // metres every wheel has rolled since the train was placed
		double driverRadius = 0.95;   // metres: four exhaust beats to a turn of the driving wheels
		double curvature = 0.0;       // 1/m under the engine
		TrainState state = TrainState::Running;
		bool steam = true;
		uint8_t traction = 0;         // 0 steam, 1 diesel, 2 electric, 3 maglev (no wheels on rails: no joints, no rumble)
		Deck deckLoco = Deck::Ground; // under the engine
		Deck deckTrain = Deck::Ground;// under most of the train
		std::vector<float> axles;     // metres behind the head, every axle
		std::vector<float> couplings; // metres behind the head, every coupling between vehicles
		std::vector<float> doors;     // metres behind the head, coach doors (they slam at a stop)
	};

	enum class TrainCue : uint8_t { Whistle, WhistleShort, Guard };

	/** A sound that plays as long as it is asked for every frame (beds, water, a cart's wheels). */
	struct LoopIn
	{
		std::string clip;             // a clip's name ("world/weir_loop"), or "synth:wind"
		Bus bus = Bus::Ambience;
		bool positional = false;
		V3 pos;
		float gain = 1.0f;
		float rate = 1.0f;            // playback speed
		float ref = 10.0f;            // metres at which gain is as given
		float rolloff = 1.0f;         // 1 = 6 dB per doubling of distance
		float maxDist = 2500.0f;
		float lowpass = 0.0f;         // Hz, 0 = none
		float send = 0.15f;           // into the reverb
		float width = 1.0f;           // stereo width of a bed; a positional loop's spread (0 point .. 1 wide)
		float attack = 1.0f;          // seconds to come up to a new gain
		float release = 1.5f;         // seconds to fade when no longer asked for
	};

	/** A one-shot: a clip, or one picked from a group ("world/moo_"), placed or not. */
	struct ShotIn
	{
		std::string group;
		Bus bus = Bus::Effects;
		bool positional = true;
		V3 pos;
		float gain = 1.0f;
		float pitch = 1.0f;
		float pitchJitter = 0.03f;    // +- share
		float gainJitter = 0.15f;     // +- share
		float ref = 10.0f, rolloff = 1.0f, maxDist = 1500.0f;
		float lowpass = 0.0f;
		float send = 0.2f;
		float delay = 0.0f;           // seconds from now
		float maxLen = 0.0f;          // seconds; 0 = the whole clip
	};

	struct Clip
	{
		std::string name;
		int channels = 1;
		std::vector<float> pcm;       // interleaved, kRate
		float peak = 0.0f, rms = 0.0f;
		size_t Frames() const { return channels > 0 ? pcm.size() / size_t(channels) : 0; }
	};

	/** A piece of music: stereo 16-bit at kRate, read off disk on a worker thread and handed to the mixer whole. */
	struct Track
	{
		std::string name;
		std::vector<int16_t> pcm;     // interleaved stereo
		size_t Frames() const { return pcm.size() / 2; }
	};
	/** A 16-bit WAV (mono or stereo, any rate: resampled linearly to kRate) into a stereo track. Any thread. */
	bool ParseTrack(const uint8_t* data, size_t size, Track& out, std::string* error = nullptr);

	/** Numbers worth arguing about, settable by name (wb.Set audio.<name> in the game). */
	struct Tune
	{
		float train = 1.0f;           // everything a train makes
		float chuff = 1.0f;
		float joints = 0.42f;
		float rumble = 1.0f;
		float whistle = 0.65f;
		float valve = 0.55f;
		float brakes = 0.5f;
		float clanks = 0.7f;
		float doors = 0.6f;
		float bridge = 1.0f;
		float doppler = 0.6f;         // share of the real travel time of sound used (latency and pitch shift)
		float reverb = 1.0f;          // wet level
		float reverbSeconds = 1.6f;
		float trainRef = 24.0f;       // metres at which a train is as loud as its clips
		float jointSpacing = 12.0f;   // metres between rail joints
		float limit = 0.89f;          // the limiter's ceiling (-1 dBFS)
		float pauseCutoff = 700.0f;   // Hz, the world while paused
		float pauseGain = 0.55f;
		float ui = 1.0f;
		float hover = 1.0f;
		float diesel = 1.0f;          // the recorded diesel engine (idle and working)
		float electric = 1.0f;        // the recorded electric motors
	};

	class Engine
	{
	public:
		Engine();
		~Engine();
		Engine(const Engine&) = delete;
		Engine& operator=(const Engine&) = delete;

		// ---- setup, before the first Render ----
		/** A 16-bit or float WAV file's bytes. Name: what the game asks for ("train/chuff_hard_03"). */
		bool AddWav(const std::string& name, const uint8_t* data, size_t size, std::string* error = nullptr);
		/** Groups the clips, makes the synthesised ones (the interface, stand-ins for missing recordings). */
		void Prepare(uint32_t seed = 1);
		std::string Describe() const;
		bool HasClip(const std::string& name) const;
		bool HasGroup(const std::string& prefix) const;
		float ClipSeconds(const std::string& name) const;
		float ClipRms(const std::string& name) const;

		// ---- the game thread, once a frame ----
		void Begin();
		void SetListener(const Listener& l);
		void SetTrain(const TrainIn& t);
		void Cue(uint32_t trainId, TrainCue cue);
		void SetLoop(uint64_t key, const LoopIn& loop);
		void Shot(const ShotIn& shot);
		void Ui(UiSound sound, float gain = 1.0f);
		void SetBus(Bus bus, float gain);
		void SetMaster(float gain);
		void SetPaused(bool paused);
		/**
		 * Music (any thread; takes effect at once, not at Commit): the playing piece fades out over fadeOut seconds and
		 * `track` (none: silence) starts after it, fading in over fadeIn (0: from its first sample, as the piece begins).
		 * The caller keeps its own reference so that a piece is never freed on the device's thread.
		 */
		void PlayMusic(std::shared_ptr<const Track> track, float fadeOut = 3.0f, float fadeIn = 0.0f);
		/** Seconds the current piece has left (0 when none plays); any thread. */
		double MusicLeft() const;
		/** False when the name is not a tuning value. */
		bool SetTune(const std::string& name, float value);
		const Tune& GetTune() const { return tuneGame_; }
		void Commit();

		// ---- the audio side: the device's thread, or the game thread in a capture ----
		void Render(float* stereo, int frames);
		/** The same, also handing out the effects and the ambience on their own (after the master gain, before the limiter). Whole blocks only (frames a multiple of kBlock). */
		void RenderStems(float* stereo, float* effects, float* ambience, int frames);

		struct Stats
		{
			int voices = 0, loops = 0, trains = 0;
			float peak = 0.0f;            // since the last read, after the limiter
			float minLimiterGain = 1.0f;  // since the last read
			float maxBend = 0.0f;         // since the last read: the largest pitch shift a train's travel time made (0.03 = 3 %)
			double renderedSeconds = 0.0;
		};
		/** Any thread; resets the peak and limiter numbers. */
		Stats TakeStats();

		struct Impl;
	private:
		std::unique_ptr<Impl> impl_;
		Tune tuneGame_;
	};

	/** The synthesised clips (WbAudioSynth.cpp): the interface's sounds and stand-ins. */
	void MakeSynthClips(std::vector<Clip>& out, uint32_t seed);
}
