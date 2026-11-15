// The mixer and the trains (WbAudioDsp.h says what this is for). Plain C++: no engine headers.
#include "WbAudioDsp.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

namespace wba
{
	namespace
	{
		constexpr double kPi = 3.14159265358979323846;
		constexpr double kSound = 343.0;           // metres a second
		constexpr int kMaxVoices = 224;
		constexpr int kMaxLoops = 72;
		constexpr int kMaxTrains = 6;
		constexpr int kDelayLen = 1 << 17;          // 2.7 s of travel time at 48 kHz
		constexpr float kBlockDt = float(kBlock) / float(kRate);

		inline float Clamp(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
		inline double ClampD(double v, double a, double b) { return v < a ? a : (v > b ? b : v); }
		inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
		inline float Smooth(float a, float b, float x)
		{
			const float t = Clamp((x - a) / (b - a), 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		}
		inline float Db(float db) { return std::pow(10.0f, db / 20.0f); }
		/** One-pole coefficient for a time constant (seconds) at the block rate. */
		inline float BlockCoef(float seconds) { return seconds <= 0.0f ? 1.0f : 1.0f - std::exp(-kBlockDt / seconds); }
		inline float LpCoef(float hz) { return hz <= 0.0f ? 1.0f : 1.0f - std::exp(-2.0f * float(kPi) * Clamp(hz, 10.0f, 22000.0f) / float(kRate)); }

		struct Rng
		{
			uint32_t s = 0x9E3779B9u;
			explicit Rng(uint32_t seed = 1) : s(seed ? seed * 2654435761u + 1u : 0x9E3779B9u) {}
			uint32_t Next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
			float F() { return float(Next() >> 8) * (1.0f / 16777216.0f); }             // 0..1
			float R(float a, float b) { return a + (b - a) * F(); }
			float N() { return F() * 2.0f - 1.0f; }                                       // -1..1
		};

		/** Paul Kellet's economy pink noise. */
		struct Pink
		{
			float b0 = 0, b1 = 0, b2 = 0;
			float Next(Rng& r)
			{
				const float w = r.N();
				b0 = 0.99765f * b0 + w * 0.0990460f;
				b1 = 0.96300f * b1 + w * 0.2965164f;
				b2 = 0.57000f * b2 + w * 1.0526913f;
				return (b0 + b1 + b2 + w * 0.1848f) * 0.18f;
			}
		};

		/** RBJ biquad, transposed direct form II. */
		struct Biquad
		{
			float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
			float Run(float x)
			{
				const float y = b0 * x + z1;
				z1 = b1 * x - a1 * y + z2;
				z2 = b2 * x - a2 * y;
				return y;
			}
			void Set(double nb0, double nb1, double nb2, double na0, double na1, double na2)
			{
				b0 = float(nb0 / na0); b1 = float(nb1 / na0); b2 = float(nb2 / na0); a1 = float(na1 / na0); a2 = float(na2 / na0);
			}
			void Lowpass(double hz, double q)
			{
				const double w = 2.0 * kPi * ClampD(hz, 10.0, 22000.0) / kRate, c = std::cos(w), al = std::sin(w) / (2.0 * q);
				Set((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
			}
			void Highpass(double hz, double q)
			{
				const double w = 2.0 * kPi * ClampD(hz, 10.0, 22000.0) / kRate, c = std::cos(w), al = std::sin(w) / (2.0 * q);
				Set((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
			}
			void Bandpass(double hz, double q)   // 0 dB peak
			{
				const double w = 2.0 * kPi * ClampD(hz, 10.0, 22000.0) / kRate, c = std::cos(w), al = std::sin(w) / (2.0 * q);
				Set(al, 0, -al, 1 + al, -2 * c, 1 - al);
			}
			void Peak(double hz, double q, double db)
			{
				const double A = std::pow(10.0, db / 40.0), w = 2.0 * kPi * ClampD(hz, 10.0, 22000.0) / kRate, c = std::cos(w), al = std::sin(w) / (2.0 * q);
				Set(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
			}
		};

		/** A slow random wander 0..1 (gusts, the life of a bed). */
		struct Wander
		{
			float v = 0.5f, target = 0.5f, vel = 0.0f, left = 0.0f;
			float Step(Rng& r, float dt, float minHold, float maxHold, float stiffness)
			{
				left -= dt;
				if (left <= 0.0f) { target = r.F(); left = r.R(minHold, maxHold); }
				vel += (target - v) * stiffness * dt;
				vel *= std::exp(-dt * 1.6f);
				v += vel * dt;
				v = Clamp(v, 0.0f, 1.0f);
				return v;
			}
		};

		/** Four-point Hermite interpolation of a mono clip (or channel c of an interleaved one). */
		inline float SampleAt(const Clip& c, double pos, int ch)
		{
			const int64_t frames = int64_t(c.Frames());
			const int64_t i = int64_t(std::floor(pos));
			const float t = float(pos - double(i));
			auto at = [&](int64_t k) -> float { return (k < 0 || k >= frames) ? 0.0f : c.pcm[size_t(k) * size_t(c.channels) + size_t(ch)]; };
			const float xm1 = at(i - 1), x0 = at(i), x1 = at(i + 1), x2 = at(i + 2);
			const float c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
			return ((c3 * t + c2) * t + c1) * t + x0;
		}
		inline float SampleLoop(const Clip& c, double pos, int ch)
		{
			const int64_t frames = int64_t(c.Frames());
			if (frames < 4) { return 0.0f; }
			const int64_t i = int64_t(std::floor(pos));
			const float t = float(pos - double(i));
			auto at = [&](int64_t k) -> float { k %= frames; if (k < 0) { k += frames; } return c.pcm[size_t(k) * size_t(c.channels) + size_t(ch)]; };
			const float xm1 = at(i - 1), x0 = at(i), x1 = at(i + 1), x2 = at(i + 2);
			const float c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
			return ((c3 * t + c2) * t + c1) * t + x0;
		}

		uint32_t Rd32(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }
		uint16_t Rd16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }

		struct SpinLock
		{
			std::atomic_flag flag;
			void Lock() { while (flag.test_and_set(std::memory_order_acquire)) {} }
			void Unlock() { flag.clear(std::memory_order_release); }
		};
	}

	double Len(const V3& a) { return std::sqrt(Dot(a, a)); }

	// ============================================================================================ the frame

	struct Frame
	{
		bool haveListener = false;
		Listener listener;
		std::vector<TrainIn> trains;
		std::vector<std::pair<uint32_t, TrainCue>> cues;
		std::vector<std::pair<uint64_t, LoopIn>> loops;
		std::vector<ShotIn> shots;
		std::vector<std::pair<UiSound, float>> ui;
		float bus[kBuses] = { 1, 1, 1, 1 };
		float master = 1.0f;
		bool paused = false;
		Tune tune;
		bool valid = false;
		void ClearEvents() { cues.clear(); shots.clear(); ui.clear(); }
	};

	// ============================================================================================ voices

	struct Spatial
	{
		float gl = 0, gr = 0, gs = 0;            // current gains (left, right, reverb send)
		float tl = 0, tr = 0, ts = 0;            // targets for this block
		float lpc = 1.0f, lpl = 0, lpr = 0;      // one-pole low-pass (air, occlusion)
		bool first = true;
	};

	struct Emitter;

	struct Voice
	{
		bool used = false;
		const Clip* clip = nullptr;
		double pos = 0.0, rate = 1.0;
		float gain = 1.0f;
		int64_t wait = 0;                        // samples before it starts
		int64_t len = 0;                         // frames it plays at most (of the clip, at its rate)
		int64_t played = 0;
		int fade = 0;                            // fade-out length in output samples at the end of len
		Bus bus = Bus::Effects;
		bool positional = false;
		V3 at;
		float ref = 10, rolloff = 1, maxDist = 1500, lowpass = 0, send = 0.2f;
		Emitter* target = nullptr;               // feeds a train's emitter instead of the mix
		uint32_t owner = 0;                      // train id when it belongs to one
		uint8_t kind = 0;                        // 1 joint, 2 chuff (for stealing)
		Spatial sp;
		uint64_t serial = 0;
	};

	struct LoopVoice
	{
		bool used = false;
		uint64_t key = 0;
		LoopIn in;
		const Clip* clip = nullptr;
		bool wind = false;
		double pos = 0.0;
		float gain = 0.0f;                       // smoothed
		bool asked = false;
		Spatial sp;
		// wind synth
		Pink pinkL, pinkR, pinkH;
		Biquad lowL, lowR, hpL, hpR, bandL, bandR;
		Wander gust, tone;
		Rng rng;
	};

	struct Emitter
	{
		std::vector<float> line;
		int w = 0;
		double delay = -1.0;                     // samples, current
		V3 p, v;                                 // where it is (audio side, predicted)
		bool havePos = false;
		Spatial sp;
		float dry[kBlock];
		int mute = 0;                            // samples of a fade after a jump
		void Clear() { std::fill(std::begin(dry), std::end(dry), 0.0f); }
	};

	struct LoopPlayer      // a loop inside a train
	{
		const Clip* clip = nullptr;
		double pos = 0.0;
		float gain = 0.0f;
		void Add(float* out, float target, float rate, float coef)
		{
			if (!clip) { return; }
			const float g0 = gain;
			gain += (target - gain) * coef;
			if (g0 < 1e-5f && gain < 1e-5f) { return; }
			const double frames = double(clip->Frames());
			for (int i = 0; i < kBlock; ++i)
			{
				const float g = g0 + (gain - g0) * (float(i) / float(kBlock));
				out[i] += SampleLoop(*clip, pos, 0) * g;
				pos += rate;
				if (pos >= frames) { pos -= frames; }
			}
		}
	};

	struct Sched { float at = 0; uint8_t what = 0; float where = 0; float gain = 1; };   // what: 1 clank, 2 door, 3 whistle, 4 release

	struct TrainVoice
	{
		bool used = false;
		uint32_t id = 0;
		TrainIn in;
		double arrival = 0.0;                    // audio clock (seconds) when `in` came
		double lastSeen = 0.0;
		float presence = 0.0f;
		bool fresh = true;
		double rolled = 0.0, speed = 0.0;
		float effort = 0.0f;
		V3 head, tail, loco;
		Emitter eng, body;
		double beatPrev = 0.0;
		uint32_t beats = 0;
		float beatRate = 0.0f;
		LoopPlayer hiss, valve, fast, roll, girder, feather;
		LoopPlayer dieselIdle, dieselRun, electricRun;   // audio (night 4): recorded engines of the trains that are not steam
		std::vector<int64_t> joint;              // per axle: index of the last joint it crossed
		double jointPhase = 0.0;
		double stillFor = 0.0, movingFor = 0.0, dwellFor = 0.0;
		bool moving = false, wasBraking = false, squealed = false, dwellPlanned = false;
		double drainUntil = -1.0;
		float valveTarget = 0.0f;
		double valveFrom = -1.0, valveTo = -1.0;
		// rumble, brakes, decks
		Pink pink, pink2;
		Biquad steamHp, steamHp2, rumbleLow, rumbleMid, wheelHiss, grind, stoneEq, girderEq, tunnelLp, tunnelLpE, squealA, squealB;
		float comb[512] = {};
		int combW = 0;
		float wStone = 0, wGirder = 0, wTunnel = 0, wTunnelE = 0;
		float grindGain = 0.0f, squealGain = 0.0f;
		Wander squealWobble;
		double motorPhase[8] = {};
		Biquad whoosh, motorNoise;
		std::vector<Sched> sched;
		double clock = 0.0;                      // seconds since it was first heard
		Rng rng;
		int whistleIndex = 0;
	};

	// ============================================================================================ reverb

	struct Reverb
	{
		static constexpr int N = 8;
		std::vector<float> lines[N];
		int len[N] = {}, pos[N] = {};
		float g[N] = {}, lp[N] = {};
		float damp = 0.35f;
		std::vector<float> pre;
		int prePos = 0, preLen = 1;
		Biquad inHp, inLp;
		float seconds = -1.0f;
		void Init()
		{
			static const int L[N] = { 1433, 1601, 1867, 2053, 2251, 2399, 2617, 2903 };
			for (int i = 0; i < N; ++i) { len[i] = L[i] * 2; lines[i].assign(size_t(len[i]), 0.0f); pos[i] = 0; lp[i] = 0; }
			preLen = int(0.028f * kRate);
			pre.assign(size_t(preLen), 0.0f);
			inHp.Highpass(180.0, 0.7);
			inLp.Lowpass(6500.0, 0.7);
			SetTime(1.9f);
		}
		void SetTime(float t)
		{
			if (std::fabs(t - seconds) < 1e-3f) { return; }
			seconds = Clamp(t, 0.2f, 8.0f);
			for (int i = 0; i < N; ++i) { g[i] = std::pow(10.0f, -3.0f * float(len[i]) / (seconds * float(kRate))); }
		}
		void Run(const float* in, float* outL, float* outR, int n)
		{
			for (int s = 0; s < n; ++s)
			{
				float x = pre[size_t(prePos)];
				pre[size_t(prePos)] = in[s];
				prePos = (prePos + 1) % preLen;
				x = inLp.Run(inHp.Run(x));
				float o[N];
				float sum = 0.0f;
				for (int i = 0; i < N; ++i)
				{
					float y = lines[i][size_t(pos[i])];
					lp[i] += (y - lp[i]) * (1.0f - damp);
					o[i] = lp[i];
					sum += o[i];
				}
				const float h = sum * (2.0f / float(N));
				for (int i = 0; i < N; ++i)
				{
					lines[i][size_t(pos[i])] = (o[i] - h) * g[i] + x * 0.35f;
					pos[i] = (pos[i] + 1) % len[i];
				}
				outL[s] += (o[0] - o[2] + o[4] - o[6]) * 0.5f;
				outR[s] += (o[1] - o[3] + o[5] - o[7]) * 0.5f;
			}
		}
	};

	// ============================================================================================ the engine

	struct Engine::Impl
	{
		std::vector<std::unique_ptr<Clip>> clips;
		std::unordered_map<std::string, const Clip*> byName;
		std::unordered_map<std::string, std::vector<const Clip*>> groups;
		bool prepared = false;

		// game side
		Frame building;
		SpinLock lock;
		Frame pending;                           // handed over, not yet taken (guarded by lock)
		std::atomic<bool> pendingNew { false };

		// audio side
		Frame cur;
		Tune tune;
		Listener ear;
		bool haveEar = false;
		V3 earP;                                 // predicted
		double earArrival = 0.0;
		double clock = 0.0;                      // seconds rendered
		uint64_t serial = 1;
		Rng rng { 77 };
		std::vector<Voice> voices;
		std::vector<LoopVoice> loops;
		std::vector<TrainVoice> trains;
		Reverb reverb;
		float busGain[kBuses] = { 1, 1, 1, 1 };
		float master = 1.0f;
		float pauseMix = 0.0f;                   // 0 running .. 1 paused
		float muffleL = 0, muffleR = 0;
		float limGain = 1.0f;
		float lastHover = -1.0f;
		float lastUi[int(UiSound::Count)] = {};
		const Clip* lastPick[8] = {};
		int lastPickAt = 0;
		// music (a mailbox of its own: PlayMusic is not part of a frame)
		struct MusicSlot { std::shared_ptr<const Track> track; double pos = 0.0; float gain = 0.0f, step = 0.0f; bool live = false; };
		SpinLock musicLock;
		std::shared_ptr<const Track> musicMail;  // guarded by musicLock
		float musicMailOut = 3.0f, musicMailIn = 0.0f;
		std::atomic<bool> musicMailNew { false };
		MusicSlot musicNow, musicOld;
		std::shared_ptr<const Track> musicQueued;
		float musicQueuedIn = 0.0f;
		bool haveQueued = false;
		std::atomic<double> musicLeft { 0.0 };
		// block buffers
		float eff[2][kBlock], amb[2][kBlock], ui[2][kBlock], mus[2][kBlock], send[kBlock];
		float delayed[2][kBlock];                // the limiter looks one block ahead
		bool haveDelayed = false;
		// stats
		std::atomic<int> statVoices { 0 }, statLoops { 0 }, statTrains { 0 };
		std::atomic<float> statPeak { 0.0f }, statLim { 1.0f }, statBend { 0.0f };

		// ---- helpers ----
		const Clip* Find(const std::string& name) const
		{
			auto it = byName.find(name);
			return it == byName.end() ? nullptr : it->second;
		}
		const Clip* Pick(const std::string& groupOrName, Rng& r)
		{
			auto it = groups.find(groupOrName);
			if (it == groups.end() || it->second.empty()) { return Find(groupOrName); }
			const std::vector<const Clip*>& g = it->second;
			if (g.size() == 1) { return g[0]; }
			// Never the same clip twice running out of the last few picks.
			for (int attempt = 0; attempt < 6; ++attempt)
			{
				const Clip* c = g[size_t(r.Next() % uint32_t(g.size()))];
				bool recent = false;
				for (const Clip* p : lastPick) { recent = recent || p == c; }
				if (!recent || attempt == 5)
				{
					lastPick[lastPickAt] = c;
					lastPickAt = (lastPickAt + 1) % int(std::size(lastPick));
					return c;
				}
			}
			return g[0];
		}
		const Clip* PickGroup(const char* realGroup, const char* synthGroup, Rng& r)
		{
			// The hot names are looked up once (Prepare): no string is built on the audio thread for them.
			const std::vector<const Clip*>* g = Cached(realGroup);
			if (!g || g->empty()) { g = Cached(synthGroup); }
			if (!g || g->empty()) { return nullptr; }
			return (*g)[size_t(r.Next() % uint32_t(g->size()))];
		}
		std::vector<std::pair<const char*, const std::vector<const Clip*>*>> cache;
		const std::vector<const Clip*>* Cached(const char* name)
		{
			for (const auto& c : cache) { if (c.first == name || std::strcmp(c.first, name) == 0) { return c.second; } }
			auto it = groups.find(name);
			return it == groups.end() ? nullptr : &it->second;
		}

		Voice* NewVoice(uint8_t kind = 0, uint32_t owner = 0, int ownerCap = 0)
		{
			// Per-train caps: joints and beats of one train never crowd out everything else.
			if (ownerCap > 0)
			{
				int count = 0;
				Voice* oldest = nullptr;
				for (Voice& v : voices)
				{
					if (v.used && v.owner == owner && v.kind == kind)
					{
						++count;
						if (!oldest || v.serial < oldest->serial) { oldest = &v; }
					}
				}
				if (count >= ownerCap && oldest) { oldest->used = false; }
			}
			for (Voice& v : voices)
			{
				if (!v.used)
				{
					v = Voice();
					v.used = true;
					v.serial = serial++;
					v.kind = kind;
					v.owner = owner;
					return &v;
				}
			}
			// Full: steal the oldest joint or beat, then the oldest of all.
			Voice* steal = nullptr;
			for (Voice& v : voices) { if (v.kind != 0 && (!steal || v.serial < steal->serial)) { steal = &v; } }
			if (!steal) { for (Voice& v : voices) { if (!steal || v.serial < steal->serial) { steal = &v; } } }
			*steal = Voice();
			steal->used = true;
			steal->serial = serial++;
			steal->kind = kind;
			steal->owner = owner;
			return steal;
		}

		/** Gains for a point source this block: distance, air, direction. */
		void Place(Spatial& sp, const V3& at, float ref, float rolloff, float maxDist, float lowpass, float sendAmt, float spread, float gain)
		{
			const V3 rel = at - earP;
			const double d = std::max(0.5, Len(rel));
			float g = gain * std::pow(Clamp(float(double(ref) / d), 0.0f, 1.0f), rolloff);
			if (d > double(maxDist) * 0.75) { g *= 1.0f - Smooth(maxDist * 0.75f, maxDist, float(d)); }
			const float x = float(Dot(rel, ear.right) / d);
			float pan = Clamp(x * 1.15f, -1.0f, 1.0f) * (1.0f - 0.65f * Clamp(spread, 0.0f, 1.0f));
			// Close by, a source is no longer a point: it widens.
			pan *= Smooth(1.0f, 6.0f, float(d));
			const float th = (pan + 1.0f) * float(kPi) * 0.25f;
			sp.tl = g * std::cos(th);
			sp.tr = g * std::sin(th);
			// The diffuse field falls off more slowly than the direct sound: far things sound further away.
			// Outdoors there is little reverberation: the hills and the trees give back a little, more of a far source.
			sp.ts = gain * sendAmt * 0.03f * std::pow(Clamp(float(double(ref) / d), 0.0f, 1.0f), 0.6f) * (d > double(maxDist) * 0.75 ? 1.0f - Smooth(maxDist * 0.75f, maxDist, float(d)) : 1.0f);
			// Air: about 3 dB at 4 kHz over 300 m, and a lot more beyond.
			float hz = 20000.0f / (1.0f + float(d) / 140.0f);
			if (lowpass > 0.0f) { hz = std::min(hz, lowpass); }
			sp.lpc = LpCoef(hz);
			if (sp.first) { sp.gl = sp.tl; sp.gr = sp.tr; sp.gs = sp.ts; sp.first = false; }
		}
		void Centre(Spatial& sp, float gain, float lowpass, float sendAmt)
		{
			const float g = gain * 0.7071f;
			sp.tl = g; sp.tr = g; sp.ts = gain * sendAmt * 0.03f;
			sp.lpc = LpCoef(lowpass > 0.0f ? lowpass : 22000.0f);
			if (sp.first) { sp.gl = sp.tl; sp.gr = sp.tr; sp.gs = sp.ts; sp.first = false; }
		}
		/** Mono x[] into a bus with ramped gains. */
		void Out(Spatial& sp, const float* x, Bus bus)
		{
			float* L = bus == Bus::Ui ? ui[0] : (bus == Bus::Ambience ? amb[0] : eff[0]);
			float* R = bus == Bus::Ui ? ui[1] : (bus == Bus::Ambience ? amb[1] : eff[1]);
			const float bg = busGain[int(bus)];
			const float dl = (sp.tl - sp.gl) / kBlock, dr = (sp.tr - sp.gr) / kBlock, ds = (sp.ts - sp.gs) / kBlock;
			float gl = sp.gl, gr = sp.gr, gs = sp.gs;
			for (int i = 0; i < kBlock; ++i)
			{
				sp.lpl += (x[i] - sp.lpl) * sp.lpc;
				const float y = sp.lpl * bg;
				gl += dl; gr += dr; gs += ds;
				L[i] += y * gl;
				R[i] += y * gr;
				if (bus != Bus::Ui) { send[i] += y * gs; }
			}
			sp.gl = sp.tl; sp.gr = sp.tr; sp.gs = sp.ts;
		}
		/** Stereo xl[], xr[] (a bed that is not placed). */
		void OutStereo(Spatial& sp, const float* xl, const float* xr, Bus bus, float width)
		{
			float* L = bus == Bus::Ui ? ui[0] : (bus == Bus::Ambience ? amb[0] : eff[0]);
			float* R = bus == Bus::Ui ? ui[1] : (bus == Bus::Ambience ? amb[1] : eff[1]);
			const float bg = busGain[int(bus)];
			const float g0 = sp.gl, g1 = sp.tl, s0 = sp.gs, s1 = sp.ts;
			const float w = Clamp(width, 0.0f, 1.5f);
			for (int i = 0; i < kBlock; ++i)
			{
				const float t = float(i + 1) / float(kBlock);
				const float g = (g0 + (g1 - g0) * t) * bg * 1.4142f;
				sp.lpl += (xl[i] - sp.lpl) * sp.lpc;
				sp.lpr += (xr[i] - sp.lpr) * sp.lpc;
				const float m = (sp.lpl + sp.lpr) * 0.5f, s = (sp.lpl - sp.lpr) * 0.5f * w;
				L[i] += (m + s) * g;
				R[i] += (m - s) * g;
				if (bus != Bus::Ui) { send[i] += m * (s0 + (s1 - s0) * t) * bg; }
			}
			sp.gl = sp.tl; sp.gr = sp.tr; sp.gs = sp.ts;
		}

		// ---- the frame arrives ----
		void Apply(Frame& f)
		{
			tune = f.tune;
			for (int b = 0; b < kBuses; ++b) { busTarget[b] = f.bus[b]; }
			masterTarget = f.master;
			paused = f.paused;
			if (f.haveListener)
			{
				const V3 old = ear.pos;
				ear = f.listener;
				earArrival = clock;
				if (!haveEar || Len(ear.pos - old) > 40.0) { earP = ear.pos; jumped = haveEar; }
				haveEar = true;
			}
			// trains
			for (TrainVoice& t : trains) { if (t.used) { t.fresh = false; } }
			for (TrainIn& in : f.trains)
			{
				TrainVoice* tv = nullptr;
				for (TrainVoice& t : trains) { if (t.used && t.id == in.id) { tv = &t; break; } }
				if (!tv)
				{
					for (TrainVoice& t : trains) { if (!t.used) { tv = &t; break; } }
					if (!tv) { continue; }
					StartTrain(*tv, in);
				}
				tv->in = std::move(in);
				tv->arrival = clock;
				tv->lastSeen = clock;
				tv->fresh = true;
			}
			// loops: everything asked for this frame; the rest fades away
			for (LoopVoice& l : loops) { l.asked = false; }
			for (auto& kv : f.loops)
			{
				LoopVoice* lv = nullptr;
				for (LoopVoice& l : loops) { if (l.used && l.key == kv.first) { lv = &l; break; } }
				if (!lv)
				{
					for (LoopVoice& l : loops) { if (!l.used) { lv = &l; break; } }
					if (!lv) { continue; }
					*lv = LoopVoice();
					lv->used = true;
					lv->key = kv.first;
					lv->rng = Rng(uint32_t(kv.first * 2654435761ull) ^ 0x5bd1e995u);
					lv->wind = kv.second.clip == "synth:wind";
					lv->clip = lv->wind ? nullptr : Find(kv.second.clip);
					if (lv->clip) { lv->pos = double(lv->rng.F()) * double(lv->clip->Frames()); }   // never two beds in step
					lv->lowL.Lowpass(380.0, 0.6); lv->lowR.Lowpass(380.0, 0.6);
					lv->hpL.Highpass(38.0, 0.7); lv->hpR.Highpass(38.0, 0.7);
					lv->bandL.Bandpass(900.0, 1.1); lv->bandR.Bandpass(900.0, 1.1);
				}
				lv->in = kv.second;
				lv->asked = true;
			}
			for (auto& c : f.cues) { OnCue(c.first, c.second); }
			for (ShotIn& s : f.shots) { StartShot(s); }
			for (auto& u : f.ui) { StartUi(u.first, u.second); }
			f.ClearEvents();
		}
		float busTarget[kBuses] = { 1, 1, 1, 1 };
		float masterTarget = 1.0f;
		bool paused = false;
		bool jumped = false;

		void StartShot(const ShotIn& s)
		{
			Voice* v = nullptr;
			const Clip* c = Pick(s.group, rng);
			if (!c) { return; }
			v = NewVoice();
			v->clip = c;
			v->rate = double(s.pitch) * (1.0 + double(rng.N() * s.pitchJitter));
			v->gain = s.gain * (1.0f + rng.N() * s.gainJitter);
			v->wait = int64_t(std::max(0.0f, s.delay) * float(kRate));
			v->len = s.maxLen > 0.0f ? int64_t(s.maxLen * float(kRate)) : int64_t(c->Frames());
			v->fade = s.maxLen > 0.0f ? int(0.02f * kRate) : 0;
			v->bus = s.bus;
			v->positional = s.positional;
			v->at = s.pos;
			v->ref = s.ref; v->rolloff = s.rolloff; v->maxDist = s.maxDist; v->lowpass = s.lowpass; v->send = s.send;
		}
		void StartUi(UiSound s, float g)
		{
			static const char* Names[] = { "ui/hover", "ui/click_", "ui/open", "ui/close", "ui/tool", "ui/confirm", "ui/warn", "ui/news", "ui/money", "ui/tick" };
			const int i = int(s);
			if (i < 0 || i >= int(UiSound::Count)) { return; }
			// A row of the same sound in one moment is one sound.
			const float minGap = s == UiSound::Hover ? 0.05f : (s == UiSound::Money ? 0.35f : (s == UiSound::Tick ? 0.035f : 0.03f));
			if (float(clock) - lastUi[i] < minGap && lastUi[i] > 0.0f) { return; }
			lastUi[i] = float(clock);
			if (s == UiSound::Click && float(clock) - lastUi[int(UiSound::Tool)] < 0.05f) { return; }
			ShotIn shot;
			shot.group = Names[i];
			shot.bus = Bus::Ui;
			shot.positional = false;
			shot.gain = g * tune.ui * (s == UiSound::Hover ? tune.hover : 1.0f);
			shot.pitchJitter = s == UiSound::Click || s == UiSound::Hover || s == UiSound::Tick ? 0.025f : 0.0f;
			shot.gainJitter = 0.06f;
			shot.send = 0.0f;
			StartShot(shot);
		}

		// ---- trains ----
		void StartTrain(TrainVoice& t, const TrainIn& in)
		{
			// Keep the delay lines' memory; everything else starts afresh.
			std::vector<float> le = std::move(t.eng.line), lb = std::move(t.body.line);
			std::vector<int64_t> joints = std::move(t.joint);
			std::vector<Sched> sched = std::move(t.sched);
			t = TrainVoice();
			t.eng.line = std::move(le); t.body.line = std::move(lb);
			std::fill(t.eng.line.begin(), t.eng.line.end(), 0.0f);
			std::fill(t.body.line.begin(), t.body.line.end(), 0.0f);
			t.joint = std::move(joints); t.joint.clear();
			t.sched = std::move(sched); t.sched.clear();
			t.used = true;
			t.id = in.id;
			t.rng = Rng(in.id * 7919u + 13u);
			t.rolled = in.rolled;
			t.speed = in.speed;
			t.beatPrev = in.rolled / BeatLen(in);
			t.jointPhase = double(t.rng.F()) * 12.0;
			t.moving = in.speed > 0.05;
			t.stillFor = t.moving ? 0.0 : 30.0;    // a train first heard standing has stood a while
			t.head = in.head; t.tail = in.tail; t.loco = in.loco;
			t.hiss.clip = Find("train/hiss_idle_loop");
			if (!t.hiss.clip) { t.hiss.clip = Find("synth/hiss_loop"); }
			t.valve.clip = Find("train/valve_loop");
			if (!t.valve.clip) { t.valve.clip = Find("synth/valve_loop"); }
			t.feather.clip = t.valve.clip;
			t.fast.clip = Find("train/exhaust_fast_loop");
			t.roll.clip = Find("train/roll_loop");
			t.girder.clip = Find("train/bridge_girder_loop");
			t.dieselIdle.clip = Find("train/diesel_idle_loop");
			t.dieselRun.clip = Find("train/diesel_run_loop");
			t.electricRun.clip = Find("train/electric_run_loop");
			for (LoopPlayer* lp : { &t.hiss, &t.valve, &t.fast, &t.roll, &t.girder, &t.feather, &t.dieselIdle, &t.dieselRun, &t.electricRun })
			{
				if (lp->clip) { lp->pos = double(t.rng.F()) * double(lp->clip->Frames()); }
			}
			t.steamHp.Highpass(220.0, 0.7);
			t.steamHp2.Highpass(220.0, 0.7);
			t.rumbleLow.Bandpass(75.0, 0.6);
			t.rumbleMid.Bandpass(240.0, 0.8);
			t.wheelHiss.Bandpass(1400.0, 0.7);
			t.grind.Bandpass(1900.0, 1.4);
			t.stoneEq.Peak(100.0, 0.8, 7.0);
			t.girderEq.Peak(170.0, 1.2, 8.0);
			t.tunnelLp.Lowpass(650.0, 0.7);
			t.tunnelLpE.Lowpass(650.0, 0.7);
			t.whoosh.Bandpass(500.0, 0.5);
			t.motorNoise.Lowpass(300.0, 0.7);
			t.squealA.Bandpass(2650.0, 40.0);
			t.squealB.Bandpass(3920.0, 50.0);
			auto& wh = groups["train/whistle_"];
			t.whistleIndex = wh.empty() ? 0 : int(in.id % uint32_t(wh.size()));
		}
		static double BeatLen(const TrainIn& in) { return 2.0 * kPi * std::max(in.driverRadius, 0.2) / 4.0; }

		V3 AlongTrain(const TrainVoice& t, float behind) const
		{
			const V3 d = t.tail - t.head;
			const double l = Len(d);
			if (l < 1e-3) { return t.head; }
			return t.head + d * ClampD(double(behind) / l, 0.0, 1.0);
		}
		void OnCue(uint32_t id, TrainCue cue)
		{
			TrainVoice* t = nullptr;
			for (TrainVoice& tv : trains) { if (tv.used && tv.id == id) { t = &tv; } }
			if (!t) { return; }
			if (cue == TrainCue::Guard)
			{
				// The guard blows his whistle at the rear of the train; the engine answers.
				const Clip* g = Find("train/guard_whistle_01");
				if (!g) { g = Find("synth/guard_whistle"); }
				if (g)
				{
					Voice* v = NewVoice();
					v->clip = g;
					v->rate = 1.0 + double(t->rng.N()) * 0.02;
					v->gain = 0.55f * tune.train;
					v->len = int64_t(g->Frames());
					v->positional = true;
					v->at = AlongTrain(*t, float(Len(t->tail - t->head)) * 0.8f) + V3(0, 0, 1.2);
					v->ref = 8.0f; v->send = 0.3f;
				}
				// Doors that were still to slam do so now, before the whistle.
				for (Sched& s : t->sched) { if (s.what == 2 && s.at > float(t->clock)) { s.at = float(t->clock) - 1.0f; } }
				Sched w; w.what = 3; w.at = float(t->clock) + 0.75f; w.gain = 1.0f;
				t->sched.push_back(w);
				// Departure: the valve settles.
				t->valveTo = std::min(t->valveTo, t->clock + 0.6);
			}
			else
			{
				Whistle(*t, cue == TrainCue::WhistleShort ? 0.55f : 1.0f);
			}
		}
		void Whistle(TrainVoice& t, float length)
		{
			// Each engine keeps its own whistle (one of the long blasts); a short warning is a short toot when there is one.
			const Clip* c = nullptr;
			auto it = groups.find("train/whistle_");
			if (it != groups.end() && !it->second.empty())
			{
				std::vector<const Clip*> longs, shorts;
				for (const Clip* w : it->second) { (double(w->Frames()) / kRate >= 1.0 ? longs : shorts).push_back(w); }
				if (length < 0.99f && !shorts.empty()) { c = shorts[size_t(t.whistleIndex) % shorts.size()]; length = 1.0f; }
				else if (!longs.empty()) { c = longs[size_t(t.whistleIndex) % longs.size()]; }
				else { c = it->second[0]; }
			}
			if (!c) { c = Find("synth/whistle"); }
			if (!c) { return; }
			Voice* v = NewVoice(3, t.id);
			v->clip = c;
			v->rate = 1.0;
			v->gain = tune.whistle * tune.train;
			v->len = int64_t(double(c->Frames()) * double(Clamp(length, 0.2f, 1.0f)));
			v->fade = length < 0.99f ? int(0.18f * kRate) : 0;
			v->target = &t.eng;
			v->owner = t.id;
		}
		void Grain(TrainVoice& t, Emitter& e, const Clip* c, float gain, double rate, int offset, float maxSeconds, uint8_t kind, int cap)
		{
			if (!c || gain <= 1e-4f) { return; }
			Voice* v = NewVoice(kind, t.id, cap);
			v->clip = c;
			v->rate = rate;
			v->gain = gain;
			v->wait = offset;
			v->len = maxSeconds > 0.0f ? std::min<int64_t>(int64_t(c->Frames()), int64_t(maxSeconds * float(kRate) * float(rate))) : int64_t(c->Frames());
			v->fade = maxSeconds > 0.0f ? int(0.015f * kRate) : 0;
			v->target = &e;
		}
		void PlaceShot(const char* group, const char* synth, const V3& at, float gain, float ref, float delay, float pitch = 1.0f)
		{
			const Clip* c = PickGroup(group, synth, rng);
			if (!c) { return; }
			Voice* v = NewVoice();
			v->clip = c;
			v->rate = double(pitch) * (1.0 + double(rng.N()) * 0.04);
			v->gain = gain * (1.0f + rng.N() * 0.15f);
			v->wait = int64_t(delay * float(kRate));
			v->len = int64_t(c->Frames());
			v->positional = true;
			v->at = at;
			v->ref = ref;
			v->send = 0.3f;
		}

		void StepTrain(TrainVoice& t)
		{
			const TrainIn& in = t.in;
			const double since = clock - t.arrival;
			const float dt = kBlockDt;
			t.clock += double(dt);
			// Presence: a train comes in and leaves without a click.
			const bool reported = clock - t.lastSeen < 0.4;
			t.presence += ((reported ? 1.0f : 0.0f) - t.presence) * BlockCoef(reported ? 0.12f : 0.35f);
			if (!reported && t.presence < 1e-3f)
			{
				t.used = false;
				for (Voice& v : voices) { if (v.used && (v.target == &t.eng || v.target == &t.body)) { v.used = false; } }
				return;
			}
			// Where it is: the last report carried forward at its speed, eased onto each new one.
			const V3 vel = in.dir * in.speed;
			const double ahead = std::min(since, 0.25);
			const V3 headT = in.head + vel * ahead, tailT = in.tail + vel * ahead, locoT = in.loco + vel * ahead;
			const float a = BlockCoef(0.04f);
			auto ease = [a](V3& p, const V3& target) { if (Len(target - p) > 30.0) { p = target; } else { p = p + (target - p) * double(a); } };
			ease(t.head, headT); ease(t.tail, tailT); ease(t.loco, locoT);
			// The wheels: rolled distance integrated here at the reported speed, pulled onto the report.
			t.speed += (in.speed - t.speed) * double(BlockCoef(0.05f));
			const double rolledPrev = t.rolled;
			const double target = in.rolled + in.speed * ahead;
			t.rolled += t.speed * double(dt);
			if (std::fabs(target - t.rolled) > 4.0) { t.rolled = target; }
			else { t.rolled += (target - t.rolled) * 0.03; }
			if (t.rolled < rolledPrev) { t.rolled = rolledPrev; }      // never back (reversing trains roll on in our count)
			const double moved = t.rolled - rolledPrev;
			const bool movingNow = t.speed > 0.05;
			const double wasStill = t.stillFor;
			if (movingNow) { t.movingFor += dt; t.stillFor = 0.0; } else { t.stillFor += dt; t.movingFor = 0.0; }

			t.eng.Clear();
			t.body.Clear();
			const float trainGain = tune.train * t.presence;

			// ---- how hard the engine works ----
			float want = 0.0f;
			if (movingNow)
			{
				if (in.state == TrainState::Braking) { want = 0.03f; }
				else if (in.state == TrainState::Starting || t.movingFor < 6.0) { want = std::max(0.85f, Clamp(0.32f + float(in.accel) / 0.3f * 0.68f, 0.3f, 1.0f)); }
				else { want = Clamp(0.30f + float(in.accel) / 0.3f * 0.70f, 0.22f, 1.0f); }
			}
			t.effort += (want - t.effort) * BlockCoef(want > t.effort ? 0.25f : 0.9f);

			// ---- starting: slack taken up along the train, the cocks open ----
			if (movingNow && !t.moving)
			{
				if (wasStill > 1.0 && t.clock > 0.5 && in.traction != 3)
				{
					float when = 0.12f + t.rng.R(0.0f, 0.06f);
					float g = 1.0f;
					for (float c : in.couplings)
					{
						Sched s; s.what = 1; s.at = float(t.clock) + when; s.where = c; s.gain = g;
						t.sched.push_back(s);
						when += t.rng.R(0.11f, 0.2f);
						g *= 0.9f;
					}
				}
				t.drainUntil = t.rolled + 2.5 * 2.0 * kPi * std::max(in.driverRadius, 0.2);
				t.squealed = false;
				t.dwellPlanned = false;
				t.valveTo = std::min(t.valveTo, t.clock);
			}
			// ---- stopping: the brakes come off, the buffers close up ----
			if (!movingNow && t.moving)
			{
				Sched r; r.what = 4; r.at = float(t.clock) + 0.35f; r.gain = 1.0f;
				t.sched.push_back(r);
				float when = 0.05f;
				float g = 0.55f;
				for (size_t i = 0; i < in.couplings.size(); ++i)
				{
					Sched s; s.what = 1; s.at = float(t.clock) + when; s.where = in.couplings[i]; s.gain = g;
					t.sched.push_back(s);
					when += t.rng.R(0.08f, 0.15f);
					g *= 0.85f;
				}
			}
			t.moving = movingNow;
			t.dwellFor = in.state == TrainState::Dwelling ? t.dwellFor + dt : 0.0;
			if (in.state == TrainState::Dwelling && !t.dwellPlanned && t.dwellFor > 0.5)
			{
				t.dwellPlanned = true;
				// Doors slam along the coaches while people get down and on.
				const int n = in.doors.empty() ? 0 : 2 + int(t.rng.Next() % 4u);
				for (int i = 0; i < n; ++i)
				{
					Sched s; s.what = 2; s.at = float(t.clock) + t.rng.R(2.5f, 14.0f);
					s.where = in.doors[size_t(t.rng.Next() % uint32_t(in.doors.size()))];
					s.gain = t.rng.R(0.5f, 1.0f);
					t.sched.push_back(s);
				}
				// Standing at the platform the safety valves may lift for a while.
				if (t.rng.F() < 0.6f)
				{
					t.valveFrom = t.clock + double(t.rng.R(4.0f, 11.0f));
					t.valveTo = t.valveFrom + double(t.rng.R(4.0f, 9.0f));
				}
			}

			// ---- the exhaust beats: four to a turn of the driving wheels ----
			const double beatLen = BeatLen(in);
			const double beatNow = t.rolled / beatLen;
			t.beatRate = float(t.speed / beatLen);
			if (in.steam && movingNow && moved > 0.0)
			{
				const double b0 = t.beatPrev;
				for (double k = std::floor(b0) + 1.0; k <= beatNow; k += 1.0)
				{
					const int offset = int(ClampD((k - b0) / std::max(beatNow - b0, 1e-9), 0.0, 1.0) * double(kBlock - 1));
					++t.beats;
					const float period = 1.0f / std::max(t.beatRate, 0.2f);
					// Uneven like a real engine: the two cylinders' beats are never quite alike.
					const float limp = (t.beats & 1u) ? 1.0f : 0.82f + 0.1f * float((t.id >> 3) & 1u);
					const float merge = Smooth(4.5f, 7.5f, t.beatRate);
					const float g = tune.chuff * trainGain * Lerp(0.18f, 1.0f, Clamp(t.effort, 0.0f, 1.0f)) * limp * t.rng.R(0.82f, 1.12f) * (1.0f - 0.65f * merge);
					const bool hard = t.effort > 0.6f && t.speed < 9.0;
					const Clip* c = hard ? PickGroup("train/chuff_hard_", "synth/chuff_", t.rng) : PickGroup("train/chuff_soft_", "synth/chuff_", t.rng);
					if (!c) { c = PickGroup("train/chuff_hard_", "synth/chuff_", t.rng); }
					if (t.effort > 0.08f) { Grain(t, t.eng, c, g, 1.0 + double(t.rng.N()) * 0.035 + double(Clamp(t.beatRate - 3.0f, 0.0f, 4.0f)) * 0.012, offset, std::min(0.6f, period * 1.3f), 2, 10); }
					// The cylinder cocks blow with each stroke for the first turns.
					if (t.rolled < t.drainUntil)
					{
						const float left = float((t.drainUntil - t.rolled) / (2.5 * 2.0 * kPi * std::max(in.driverRadius, 0.2)));
						const Clip* d = PickGroup("train/drain_", "synth/drain_", t.rng);
						Grain(t, t.eng, d, 0.55f * trainGain * Clamp(left * 1.6f, 0.15f, 1.0f) * t.rng.R(0.8f, 1.1f), 1.0 + double(t.rng.N()) * 0.04, offset, std::min(0.7f, period * 1.6f), 4, 4);
					}
				}
			}
			t.beatPrev = beatNow;

			// ---- the engine standing and running: hiss, valves, the merged roar at speed ----
			const float coef = BlockCoef(0.08f);
			const float standing = movingNow ? Clamp(1.0f - float(t.speed) / 3.0f, 0.15f, 1.0f) : 1.0f;
			// Steam escaping is a high sound: the recordings' low murmur (fire, pump, room) is taken out.
			float steamBuf[kBlock] = {};
			t.hiss.Add(steamBuf, 0.32f * trainGain * standing * (in.steam ? 1.0f : 0.0f), 1.0f, coef);
			const bool lifted = t.clock >= t.valveFrom && t.clock < t.valveTo;
			t.valveTarget += ((lifted ? 1.0f : 0.0f) - t.valveTarget) * BlockCoef(lifted ? 0.35f : 0.5f);
			t.valve.Add(steamBuf, tune.valve * trainGain * t.valveTarget * (in.steam ? 1.0f : 0.0f), 1.0f, coef);
			t.feather.Add(steamBuf, tune.valve * 0.12f * trainGain * (movingNow ? 0.0f : 1.0f) * (in.steam ? 1.0f : 0.0f), 1.17f, BlockCoef(0.6f));
			for (int i = 0; i < kBlock; ++i) { t.eng.dry[i] += t.steamHp.Run(t.steamHp2.Run(steamBuf[i])); }
			// The merged roar is the exhaust of an engine working: light while it only holds its speed.
			const float fastShare = Smooth(3.8f, 7.0f, t.beatRate) * Clamp((t.effort - 0.15f) * 1.6f, 0.0f, 1.0f);
			t.fast.Add(t.eng.dry, 0.6f * tune.chuff * trainGain * fastShare * (in.steam ? 1.0f : 0.0f), Clamp(t.beatRate / 6.6f, 0.85f, 1.22f), coef);

			// ---- engines that are not steam: a diesel's drone, an electric's motor whine, a maglev's hum and rush of air ----
			if (in.traction == 1 || in.traction == 2 || in.traction == 3)
			{
				const float sp = float(t.speed);
				float f0 = 0.0f, g = 0.0f;
				int partials = 0;
				if (in.traction == 1) { f0 = Lerp(24.0f, 46.0f, Clamp(t.effort * 0.7f + sp / 60.0f, 0.0f, 1.0f)); g = 0.16f * (0.45f + 0.55f * t.effort); partials = 8; }
				else if (in.traction == 2) { f0 = 70.0f + sp * 22.0f; g = 0.035f * Clamp(sp / 4.0f, 0.0f, 1.0f) * (0.4f + 0.6f * t.effort); partials = 3; }
				else { f0 = 100.0f; g = 0.02f; partials = 2; }
				// The recorded engines (ElevenLabs, the working notes), at the level of the steam recordings (-20 dBFS RMS);
				// the synthesised drone or whine stays under them as body.
				auto Norm = [](const LoopPlayer& lp) { return lp.clip && lp.clip->rms > 1e-5f ? 0.1f / lp.clip->rms : 0.0f; };
				if (in.traction == 1 && t.dieselRun.clip)
				{
					const float work = Clamp(t.effort * 1.2f + sp / 45.0f, 0.0f, 1.0f);
					t.dieselIdle.Add(t.eng.dry, tune.diesel * trainGain * Norm(t.dieselIdle) * 0.55f * (1.0f - work), 1.0f, coef);
					t.dieselRun.Add(t.eng.dry, tune.diesel * trainGain * Norm(t.dieselRun) * (0.25f + 0.6f * work), Clamp(0.88f + 0.22f * work, 0.88f, 1.12f), coef);
					g *= 0.35f;
				}
				else if (in.traction == 2 && t.electricRun.clip)
				{
					const float run = Clamp(sp / 6.0f, 0.0f, 1.0f);
					t.electricRun.Add(t.eng.dry, tune.electric * trainGain * Norm(t.electricRun) * 0.6f * run * (0.55f + 0.45f * t.effort), Clamp(0.75f + sp / 120.0f, 0.75f, 1.35f), coef);
					g *= 0.5f;
				}
				const float wg = in.traction == 3 ? 0.6f * Clamp((sp / 50.0f) * (sp / 50.0f), 0.0f, 2.0f) : 0.0f;
				t.whoosh.Bandpass(380.0 + 14.0 * double(sp), 0.5);
				for (int i = 0; i < kBlock; ++i)
				{
					float x = 0.0f;
					for (int k = 1; k <= partials; ++k)
					{
						double& ph = t.motorPhase[k - 1];
						ph += 2.0 * kPi * double(f0) * k / kRate;
						if (ph > 2.0 * kPi) { ph -= 2.0 * kPi; }
						x += float(std::sin(ph)) / float(k) * (in.traction == 1 && (k & 1) == 0 ? 1.3f : 1.0f);
					}
					const float n = t.pink2.Next(t.rng);
					x = x * g + t.motorNoise.Run(n) * g * (in.traction == 1 ? 1.2f : 0.2f);
					t.eng.dry[i] += x * trainGain;
					t.body.dry[i] += t.whoosh.Run(n) * wg * trainGain;
				}
			}

			// ---- the wheels: every axle over every rail joint ----
			const double L = std::max(3.0, double(tune.jointSpacing));
			if (t.joint.size() != in.axles.size())
			{
				t.joint.resize(in.axles.size());
				for (size_t i = 0; i < in.axles.size(); ++i) { t.joint[i] = int64_t(std::floor((t.rolled - double(in.axles[i]) + t.jointPhase) / L)); }
			}
			if (movingNow && moved > 0.0 && t.speed > 0.4 && in.traction != 3)
			{
				const float sp = float(t.speed);
				const float jg = tune.joints * trainGain * Clamp(std::pow(sp / 14.0f, 0.8f), 0.12f, 1.35f);
				for (size_t i = 0; i < in.axles.size(); ++i)
				{
					const double s1 = t.rolled - double(in.axles[i]) + t.jointPhase;
					const int64_t idx = int64_t(std::floor(s1 / L));
					if (idx > t.joint[i])
					{
						const double crossAt = double(idx) * L;
						const double s0 = s1 - moved;
						const int offset = int(ClampD((crossAt - s0) / std::max(moved, 1e-9), 0.0, 1.0) * double(kBlock - 1));
						const bool heavy = in.axles[i] < 16.0f;           // the engine and tender ride harder
						// The recorded knock is heavy (taken inside a coach); outside, the wheel also strikes the rail end with a
						// metallic clack: a struck-metal transient goes on top of it.
						const float g = jg * (heavy ? 1.3f : 1.0f) * t.rng.R(0.75f, 1.1f);
						const double pitch = (heavy ? 0.9 : 1.0) * (1.0 + double(t.rng.N()) * 0.05);
						const Clip* c = PickGroup("train/joint_", "synth/joint_", t.rng);
						Grain(t, t.body, c, g, pitch, offset, 0.35f, 1, 28);
						const std::vector<const Clip*>* recorded = Cached("train/joint_");
						if (recorded && !recorded->empty()) { Grain(t, t.body, PickGroup("synth/joint_", "synth/joint_", t.rng), g * 0.55f, pitch * (1.0 + double(t.rng.N()) * 0.04), offset, 0.25f, 1, 28); }
					}
					t.joint[i] = idx;
				}
			}

			// ---- rumble, brakes, squeal ----
			const float spd = float(t.speed);
			const float rum = in.traction == 3 ? 0.0f : tune.rumble * trainGain * Clamp(std::pow(spd / 20.0f, 1.25f), 0.0f, 1.6f);
			const bool braking = in.state == TrainState::Braking && movingNow;
			t.grindGain += ((braking && spd < 12.0f ? Clamp(spd / 6.0f, 0.15f, 1.0f) : 0.0f) - t.grindGain) * BlockCoef(0.3f);
			const float squealWant = (braking && spd < 5.5f && spd > 0.15f) ? (1.0f - spd / 5.5f) : 0.0f;
			t.squealGain += (squealWant - t.squealGain) * BlockCoef(0.25f);
			const float wob = t.squealWobble.Step(t.rng, kBlockDt, 0.15f, 0.6f, 30.0f);
			for (int i = 0; i < kBlock; ++i)
			{
				const float n = t.pink.Next(t.rng);
				const float n2 = t.pink2.Next(t.rng);
				float x = t.rumbleLow.Run(n) * 1.3f + t.rumbleMid.Run(n) * 0.55f + t.wheelHiss.Run(n2) * 0.12f * Clamp(spd / 18.0f, 0.0f, 1.0f);
				x *= rum * 0.65f;
				x += t.grind.Run(n2) * t.grindGain * tune.brakes * trainGain * 0.18f;
				const float sq = (t.squealA.Run(n2) * (0.6f + 0.4f * wob) + t.squealB.Run(n2) * (0.4f + 0.5f * (1.0f - wob))) * 6.0f;
				x += sq * t.squealGain * t.squealGain * tune.brakes * trainGain * 0.25f;
				t.body.dry[i] += x;
			}
			if (squealWant > 0.4f && !t.squealed)
			{
				t.squealed = true;
				const Clip* c = groups.count("train/squeal_") ? Pick("train/squeal_", t.rng) : nullptr;
				if (c) { Grain(t, t.body, c, tune.brakes * trainGain * t.rng.R(0.5f, 0.9f), 1.0 + double(t.rng.N()) * 0.05, 0, 0.0f, 5, 2); }
			}
			if (in.traction != 3) t.roll.Add(t.body.dry, 0.4f * tune.rumble * trainGain * Clamp(spd / 18.0f, 0.0f, 1.3f), Clamp(0.75f + spd / 50.0f, 0.75f, 1.35f), coef);

			// ---- what was scheduled: clanks, doors, the answer to the guard, the brake release ----
			for (size_t i = 0; i < t.sched.size();)
			{
				Sched& s = t.sched[i];
				if (float(t.clock) < s.at) { ++i; continue; }
				if (s.what == 1) { PlaceShot("train/clank_", "synth/clank_", AlongTrain(t, s.where) + V3(0, 0, 0.9), tune.clanks * trainGain * s.gain, tune.trainRef * 0.8f, 0.0f, t.rng.R(0.92f, 1.08f)); }
				else if (s.what == 2) { PlaceShot("train/door_", "synth/clank_", AlongTrain(t, s.where) + V3(0, 0, 1.6), tune.doors * trainGain * s.gain, tune.trainRef * 0.6f, 0.0f); }
				else if (s.what == 3) { Whistle(t, 1.0f); }
				else if (s.what == 4 && in.steam)
				{
					const Clip* c = Find("synth/release");
					if (c) { Grain(t, t.eng, c, 0.4f * trainGain, 1.0, 0, 0.0f, 6, 2); }
				}
				t.sched[i] = t.sched.back();
				t.sched.pop_back();
			}
		}

		/** After the grains are in: what the train runs on changes how all of it sounds. */
		void Decks(TrainVoice& t)
		{
			const TrainIn& in = t.in;
			const float trainGain = tune.train * t.presence;
			const float spd = float(t.speed);
			const float coef = BlockCoef(0.08f);
			// ---- decks: a girder bridge drums, a stone viaduct booms hollow, a tunnel swallows it ----
			const float dc = BlockCoef(0.35f);
			t.wStone += ((in.deckTrain == Deck::Stone ? 1.0f : 0.0f) - t.wStone) * dc;
			t.wGirder += ((in.deckTrain == Deck::Girder ? 1.0f : 0.0f) - t.wGirder) * dc;
			t.wTunnel += ((in.deckTrain == Deck::Tunnel ? 1.0f : 0.0f) - t.wTunnel) * dc;
			t.wTunnelE += ((in.deckLoco == Deck::Tunnel ? 1.0f : 0.0f) - t.wTunnelE) * dc;
			t.girder.Add(t.body.dry, 1.2f * tune.bridge * trainGain * t.wGirder * Clamp(spd / 15.0f, 0.0f, 1.2f), Clamp(0.8f + spd / 60.0f, 0.8f, 1.25f), coef);
			for (int i = 0; i < kBlock; ++i)
			{
				float x = t.body.dry[i];
				const float st = t.stoneEq.Run(x);
				const float c = t.comb[size_t((t.combW - 431 + 512) % 512)];
				const float hollow = st + c * 0.5f;
				t.comb[size_t(t.combW)] = hollow;
				t.combW = (t.combW + 1) % 512;
				const float gi = t.girderEq.Run(x);
				// Up on a bridge nothing screens the wheels: louder, and the deck itself sounds.
				x = x * (1.0f - t.wStone - t.wGirder) + hollow * t.wStone * 0.95f * tune.bridge + gi * t.wGirder * 1.05f * tune.bridge;
				const float tl = t.tunnelLp.Run(x);
				t.body.dry[i] = x * (1.0f - t.wTunnel) + tl * t.wTunnel * 0.5f;
				const float e = t.eng.dry[i];
				const float te = t.tunnelLpE.Run(e);
				t.eng.dry[i] = e * (1.0f - t.wTunnelE) + te * t.wTunnelE * 0.45f;
			}

		}

		/** A train's emitter: its dry signal through the travel time of sound, then into the mix. */
		void Emit(TrainVoice& t, Emitter& e, const V3& at, float spread)
		{
			if (e.line.empty()) { e.line.assign(size_t(kDelayLen), 0.0f); }
			const double d = Len(at - earP);
			double want = std::min(double(kDelayLen - 8), double(tune.doppler) * d / kSound * kRate);
			const double err = want - e.delay;
			if (e.delay < 0.0 || jumped || std::fabs(err) > 0.4 * kRate)
			{
				// A cut: the travel time jumps; a short fade hides it.
				e.delay = want;
				e.mute = int(0.012f * kRate);
			}
			else
			{
				// Only the train's own motion bends its pitch. The camera is not a listener in the world: when the
				// player pans or zooms, the travel time follows slowly (at most a 3 % shift) instead of warbling.
				const double natural = double(tune.doppler) * (std::fabs(t.speed) + 2.0) / kSound * kBlock;
				const double step = std::max(natural, std::fabs(err) > 0.03 * kRate ? 0.03 * kBlock : 0.0);
				want = e.delay + ClampD(err, -step, step);
			}
			const double d0 = e.delay, dd = (want - d0) / kBlock;
			if (e.mute == 0 && float(std::fabs(dd)) > statBend.load()) { statBend.store(float(std::fabs(dd))); }
			float out[kBlock];
			const int mask = kDelayLen - 1;
			for (int i = 0; i < kBlock; ++i)
			{
				e.line[size_t(e.w)] = e.dry[i];
				const double rp = double(e.w) - (d0 + dd * double(i + 1));
				const int i0 = int(std::floor(rp));
				const float fr = float(rp - double(i0));
				const float x0 = e.line[size_t(i0 & mask)], x1 = e.line[size_t((i0 + 1) & mask)];
				out[i] = x0 + (x1 - x0) * fr;
				if (e.mute > 0) { out[i] *= 0.0f; --e.mute; }
				e.w = (e.w + 1) & mask;
			}
			e.delay = want;
			Place(e.sp, at, tune.trainRef, 1.0f, 3500.0f, 0.0f, 0.32f + 0.25f * t.wStone + 0.3f * t.wTunnel, spread, 1.0f);
			Out(e.sp, out, Bus::Effects);
		}

		void RenderVoice(Voice& v)
		{
			float x[kBlock] = {};
			const Clip& c = *v.clip;
			const bool stereo = c.channels == 2;
			int start = 0;
			if (v.wait > 0)
			{
				if (v.wait >= kBlock) { v.wait -= kBlock; return; }
				start = int(v.wait);
				v.wait = 0;
			}
			const int64_t frames = std::min<int64_t>(int64_t(c.Frames()), v.len);
			for (int i = start; i < kBlock; ++i)
			{
				if (v.pos >= double(frames)) { v.used = false; break; }
				float s = stereo ? 0.5f * (SampleAt(c, v.pos, 0) + SampleAt(c, v.pos, 1)) : SampleAt(c, v.pos, 0);
				if (v.fade > 0)
				{
					const double left = (double(frames) - v.pos) / v.rate;
					if (left < double(v.fade)) { s *= float(left / double(v.fade)); }
				}
				x[i] = s * v.gain;
				v.pos += v.rate;
			}
			if (v.target)
			{
				for (int i = 0; i < kBlock; ++i) { v.target->dry[i] += x[i]; }
				return;
			}
			if (v.positional) { Place(v.sp, v.at, v.ref, v.rolloff, v.maxDist, v.lowpass, v.send, 0.0f, 1.0f); }
			else { Centre(v.sp, 1.0f, v.lowpass, v.send); }
			Out(v.sp, x, v.bus);
		}

		void RenderLoop(LoopVoice& l)
		{
			const LoopIn& in = l.in;
			const float target = l.asked ? in.gain : 0.0f;
			l.gain += (target - l.gain) * BlockCoef(l.asked ? std::max(0.05f, in.attack) : std::max(0.05f, in.release));
			if (!l.asked && l.gain < 1e-4f) { l.used = false; return; }
			float xl[kBlock], xr[kBlock];
			if (l.wind)
			{
				const float gust = l.gust.Step(l.rng, kBlockDt, 2.0f, 7.0f, 0.9f);
				const float tone = l.tone.Step(l.rng, kBlockDt, 1.5f, 5.0f, 1.2f);
				l.bandL.Bandpass(520.0 + 900.0 * double(tone), 1.0);
				l.bandR.Bandpass(560.0 + 860.0 * double(tone), 1.0);
				const float level = 0.35f + 0.85f * gust * gust;
				for (int i = 0; i < kBlock; ++i)
				{
					const float a = l.pinkL.Next(l.rng), b = l.pinkR.Next(l.rng), h = l.pinkH.Next(l.rng);
					xl[i] = (l.hpL.Run(l.lowL.Run(a)) * 1.6f + l.bandL.Run(a * 0.7f + h * 0.3f) * 0.22f * gust) * level;
					xr[i] = (l.hpR.Run(l.lowR.Run(b)) * 1.6f + l.bandR.Run(b * 0.7f + h * 0.3f) * 0.22f * gust) * level;
				}
				windGust = gust;
			}
			else
			{
				if (!l.clip) { if (!l.asked) { l.used = false; } return; }
				const Clip& c = *l.clip;
				const double frames = double(c.Frames());
				const double rate = double(std::max(0.05f, in.rate));
				for (int i = 0; i < kBlock; ++i)
				{
					if (c.channels == 2) { xl[i] = SampleLoop(c, l.pos, 0); xr[i] = SampleLoop(c, l.pos, 1); }
					else { xl[i] = xr[i] = SampleLoop(c, l.pos, 0); }
					l.pos += rate;
					if (l.pos >= frames) { l.pos -= frames; }
				}
			}
			if (in.positional)
			{
				for (int i = 0; i < kBlock; ++i) { xl[i] = 0.5f * (xl[i] + xr[i]); }
				Place(l.sp, in.pos, in.ref, in.rolloff, in.maxDist, in.lowpass, in.send, in.width, l.gain);
				Out(l.sp, xl, in.bus);
			}
			else
			{
				Centre(l.sp, l.gain, in.lowpass, in.send);
				l.sp.tl = l.gain * 0.7071f;
				OutStereo(l.sp, xl, xr, in.bus, in.width);
			}
		}
		float windGust = 0.5f;
		Biquad hpL1, hpL2, hpR1, hpR2;
		float* stemFx = nullptr;
		float* stemAmb = nullptr;
		float tail[2 * kBlock] = {};
		int tailLeft = 0;

		void PlaySlot(MusicSlot& sl)
		{
			if (!sl.live || !sl.track) { sl.live = false; return; }
			const std::vector<int16_t>& pcm = sl.track->pcm;
			const size_t n = sl.track->Frames();
			size_t p = size_t(sl.pos);
			for (int i = 0; i < kBlock; ++i, ++p)
			{
				if (p >= n) { sl.live = false; break; }
				const float g = sl.gain * (1.0f / 32768.0f);
				mus[0][i] += float(pcm[2 * p]) * g;
				mus[1][i] += float(pcm[2 * p + 1]) * g;
				sl.gain = Clamp(sl.gain + sl.step, 0.0f, 1.0f);
				if (sl.step < 0.0f && sl.gain <= 0.0f) { sl.live = false; break; }
			}
			sl.pos = double(p);
		}

		void RenderMusic()
		{
			std::memset(mus, 0, sizeof(mus));
			if (musicMailNew.load())
			{
				std::shared_ptr<const Track> mail;
				float out = 3.0f, in = 0.0f;
				musicLock.Lock();
				mail = std::move(musicMail);
				musicMail.reset();
				out = musicMailOut;
				in = musicMailIn;
				musicMailNew = false;
				musicLock.Unlock();
				// The piece playing fades out; the new one waits for it to be gone.
				if (musicNow.live && out > 0.0f)
				{
					if (!musicOld.live || musicNow.gain >= musicOld.gain) { musicOld = musicNow; musicOld.step = -1.0f / (out * float(kRate)); }
				}
				musicNow = MusicSlot();
				musicQueued = std::move(mail);
				musicQueuedIn = in;
				haveQueued = true;
			}
			if (haveQueued && !musicOld.live)
			{
				haveQueued = false;
				if (musicQueued)
				{
					musicNow.track = std::move(musicQueued);
					musicNow.pos = 0.0;
					musicNow.gain = musicQueuedIn > 0.0f ? 0.0f : 1.0f;
					musicNow.step = musicQueuedIn > 0.0f ? 1.0f / (musicQueuedIn * float(kRate)) : 0.0f;
					musicNow.live = true;
				}
				musicQueued.reset();
			}
			PlaySlot(musicOld);
			PlaySlot(musicNow);
			if (!musicOld.live) { musicOld.track.reset(); }
			if (!musicNow.live) { musicNow.track.reset(); }
			musicLeft.store(musicNow.live && musicNow.track ? (double(musicNow.track->Frames()) - musicNow.pos) / double(kRate) : (haveQueued ? 1.0 : 0.0));
		}

		void RenderBlock(float* outStereo)
		{
			std::memset(eff, 0, sizeof(eff));
			std::memset(amb, 0, sizeof(amb));
			std::memset(ui, 0, sizeof(ui));
			std::memset(send, 0, sizeof(send));
			for (int b = 0; b < kBuses; ++b) { busGain[b] += (busTarget[b] - busGain[b]) * BlockCoef(0.08f); }
			master += (masterTarget - master) * BlockCoef(0.08f);
			if (tune.reverbSeconds != reverb.seconds) { reverb.SetTime(tune.reverbSeconds); }
			// the ear, carried forward between reports
			if (haveEar)
			{
				const double ahead = std::min(clock - earArrival, 0.1);
				const V3 target = ear.pos + ear.vel * ahead;
				earP = Len(target - earP) > 40.0 ? target : earP + (target - earP) * double(BlockCoef(0.03f));
			}
			int nTrains = 0;
			for (TrainVoice& t : trains)
			{
				if (!t.used) { continue; }
				StepTrain(t);
			}
			// Every voice: the beats and joints go into their train's emitters, the rest into the mix.
			int nVoices = 0;
			for (Voice& v : voices) { if (v.used) { ++nVoices; RenderVoice(v); } }
			for (TrainVoice& t : trains)
			{
				if (!t.used) { continue; }
				++nTrains;
				Decks(t);
				// The engine from its chimney; the wheels from the nearest point of the train.
				const V3 seg = t.tail - t.head;
				const double l2 = std::max(Dot(seg, seg), 1e-6);
				const double u = ClampD(Dot(earP - t.head, seg) / l2, 0.0, 1.0);
				const V3 nearest = t.head + seg * u + V3(0, 0, 0.6);
				Emit(t, t.eng, t.loco + V3(0, 0, 3.2), 0.0f);
				Emit(t, t.body, nearest, 0.35f);
			}
			int nLoops = 0;
			for (LoopVoice& l : loops) { if (l.used) { ++nLoops; RenderLoop(l); } }
			RenderMusic();
			const float musicGain = busGain[int(Bus::Music)];
			jumped = false;
			// The valley's air.
			float rl[kBlock] = {}, rr[kBlock] = {};
			reverb.Run(send, rl, rr, kBlock);
			const float wet = tune.reverb;
			// Paused: the world goes behind glass, the interface stays crisp.
			pauseMix += ((paused ? 1.0f : 0.0f) - pauseMix) * BlockCoef(0.12f);
			const float mc = LpCoef(Lerp(20000.0f, tune.pauseCutoff, pauseMix));
			const float mg = Lerp(1.0f, tune.pauseGain, pauseMix);
			float peak = 0.0f;
			float mixed[2][kBlock];
			if (stemFx)
			{
				for (int i = 0; i < kBlock; ++i)
				{
					stemFx[2 * i] = eff[0][i] * master; stemFx[2 * i + 1] = eff[1][i] * master;
					stemAmb[2 * i] = amb[0][i] * master; stemAmb[2 * i + 1] = amb[1][i] * master;
				}
			}
			for (int i = 0; i < kBlock; ++i)
			{
				// Nothing below about 28 Hz: it cannot be heard, only takes headroom and muddies small speakers.
				float L = hpL2.Run(hpL1.Run(eff[0][i] + amb[0][i] + rl[i] * wet));
				float R = hpR2.Run(hpR1.Run(eff[1][i] + amb[1][i] + rr[i] * wet));
				muffleL += (L - muffleL) * mc;
				muffleR += (R - muffleR) * mc;
				L = (pauseMix > 1e-3f ? muffleL : L) * mg + ui[0][i] + mus[0][i] * musicGain;
				R = (pauseMix > 1e-3f ? muffleR : R) * mg + ui[1][i] + mus[1][i] * musicGain;
				L *= master; R *= master;
				mixed[0][i] = L; mixed[1][i] = R;
				peak = std::max(peak, std::max(std::fabs(L), std::fabs(R)));
			}
			// The limiter: it sees this block before it plays (the output is one block late) and eases
			// its gain down in time for the loudest sample; it lets go over a quarter of a second.
			const float ceiling = tune.limit;
			const float want = peak > ceiling ? ceiling / peak : 1.0f;
			const float g0 = limGain;
			float g1 = want < limGain ? want : limGain + (want - limGain) * BlockCoef(0.25f);
			if (haveDelayed)
			{
				for (int i = 0; i < kBlock; ++i)
				{
					const float g = g0 + (g1 - g0) * float(i + 1) / float(kBlock);
					const float l = delayed[0][i] * std::min(g, g0), r = delayed[1][i] * std::min(g, g0);
					outStereo[2 * i] = Clamp(l, -0.995f, 0.995f);
					outStereo[2 * i + 1] = Clamp(r, -0.995f, 0.995f);
				}
			}
			else
			{
				for (int i = 0; i < 2 * kBlock; ++i) { outStereo[i] = 0.0f; }
			}
			limGain = g1;
			std::memcpy(delayed, mixed, sizeof(mixed));
			haveDelayed = true;
			float outPeak = 0.0f;
			for (int i = 0; i < 2 * kBlock; ++i) { outPeak = std::max(outPeak, std::fabs(outStereo[i])); }
			if (outPeak > statPeak.load()) { statPeak.store(outPeak); }
			if (limGain < statLim.load()) { statLim.store(limGain); }
			statVoices.store(nVoices);
			statLoops.store(nLoops);
			statTrains.store(nTrains);
			clock += double(kBlockDt);
		}
	};

	// ============================================================================================ public

	Engine::Engine() : impl_(new Impl())
	{
		impl_->voices.resize(kMaxVoices);
		impl_->loops.resize(kMaxLoops);
		impl_->trains.resize(kMaxTrains);
		for (TrainVoice& t : impl_->trains)
		{
			// The delay lines are made here, not on the audio thread when a train first comes near.
			t.eng.line.assign(size_t(kDelayLen), 0.0f);
			t.body.line.assign(size_t(kDelayLen), 0.0f);
			t.joint.reserve(256);
			t.sched.reserve(64);
		}
		impl_->reverb.Init();
		for (Biquad* b : { &impl_->hpL1, &impl_->hpL2, &impl_->hpR1, &impl_->hpR2 }) { b->Highpass(28.0, 0.707); }
	}

	Engine::~Engine() = default;

	bool Engine::AddWav(const std::string& name, const uint8_t* d, size_t size, std::string* error)
	{
		auto fail = [&](const char* why) { if (error) { *error = name + ": " + why; } return false; };
		if (size < 44 || std::memcmp(d, "RIFF", 4) != 0 || std::memcmp(d + 8, "WAVE", 4) != 0) { return fail("not a WAV file"); }
		int format = 0, channels = 0, bits = 0;
		uint32_t rate = 0;
		const uint8_t* data = nullptr;
		size_t dataSize = 0;
		size_t at = 12;
		while (at + 8 <= size)
		{
			const uint32_t chunk = Rd32(d + at + 4);
			const uint8_t* body = d + at + 8;
			const size_t avail = std::min<size_t>(chunk, size - at - 8);
			if (std::memcmp(d + at, "fmt ", 4) == 0 && avail >= 16)
			{
				format = Rd16(body);
				channels = Rd16(body + 2);
				rate = Rd32(body + 4);
				bits = Rd16(body + 14);
				if (format == 0xFFFE && avail >= 26) { format = Rd16(body + 24); }
			}
			else if (std::memcmp(d + at, "data", 4) == 0)
			{
				data = body;
				dataSize = avail;
			}
			at += 8 + size_t(chunk) + (chunk & 1u);
		}
		if (!data || channels < 1 || channels > 2) { return fail("no data, or not mono or stereo"); }
		if (!((format == 1 && bits == 16) || (format == 3 && bits == 32))) { return fail("only 16-bit PCM or 32-bit float"); }
		std::unique_ptr<Clip> c(new Clip());
		c->name = name;
		c->channels = channels;
		const size_t n = dataSize / size_t(bits / 8);
		std::vector<float> raw(n);
		for (size_t i = 0; i < n; ++i)
		{
			if (bits == 16) { raw[i] = float(int16_t(Rd16(data + i * 2))) / 32768.0f; }
			else { float f; std::memcpy(&f, data + i * 4, 4); raw[i] = f; }
		}
		if (rate == uint32_t(kRate) || rate == 0) { c->pcm = std::move(raw); }
		else
		{
			// Linear resampling: staging decodes everything at 48 kHz, this is only a safety net.
			const size_t inFrames = n / size_t(channels);
			const double step = double(rate) / double(kRate);
			const size_t outFrames = size_t(double(inFrames) / step);
			c->pcm.resize(outFrames * size_t(channels));
			for (size_t f = 0; f < outFrames; ++f)
			{
				const double p = double(f) * step;
				const size_t i0 = std::min(size_t(p), inFrames - 1), i1 = std::min(i0 + 1, inFrames - 1);
				const float t = float(p - double(i0));
				for (int ch = 0; ch < channels; ++ch) { c->pcm[f * size_t(channels) + size_t(ch)] = raw[i0 * size_t(channels) + size_t(ch)] * (1 - t) + raw[i1 * size_t(channels) + size_t(ch)] * t; }
			}
		}
		double sum = 0.0;
		for (float v : c->pcm) { c->peak = std::max(c->peak, std::fabs(v)); sum += double(v) * double(v); }
		c->rms = c->pcm.empty() ? 0.0f : float(std::sqrt(sum / double(c->pcm.size())));
		impl_->byName[c->name] = c.get();
		impl_->clips.push_back(std::move(c));
		return true;
	}

	void Engine::Prepare(uint32_t seed)
	{
		Impl& m = *impl_;
		std::vector<Clip> synth;
		MakeSynthClips(synth, seed);
		for (Clip& s : synth)
		{
			if (m.byName.count(s.name)) { continue; }
			std::unique_ptr<Clip> c(new Clip(std::move(s)));
			double sum = 0.0;
			for (float v : c->pcm) { c->peak = std::max(c->peak, std::fabs(v)); sum += double(v) * double(v); }
			c->rms = c->pcm.empty() ? 0.0f : float(std::sqrt(sum / double(c->pcm.size())));
			m.byName[c->name] = c.get();
			m.clips.push_back(std::move(c));
		}
		// Groups: "train/chuff_hard_03" belongs to "train/chuff_hard_"; "ui/click_2" to "ui/click_".
		m.groups.clear();
		for (const auto& c : m.clips)
		{
			const std::string& n = c->name;
			size_t e = n.size();
			while (e > 0 && n[e - 1] >= '0' && n[e - 1] <= '9') { --e; }
			if (e < n.size() && e > 0 && n[e - 1] == '_') { m.groups[n.substr(0, e)].push_back(c.get()); }
		}
		for (auto& g : m.groups) { std::sort(g.second.begin(), g.second.end(), [](const Clip* a, const Clip* b) { return a->name < b->name; }); }
		static const char* Hot[] = { "train/chuff_hard_", "train/chuff_soft_", "synth/chuff_", "train/joint_", "synth/joint_", "train/drain_", "synth/drain_",
			"train/clank_", "synth/clank_", "train/door_", "train/squeal_", "train/whistle_" };
		m.cache.clear();
		for (const char* h : Hot) { auto it = m.groups.find(h); m.cache.emplace_back(h, it == m.groups.end() ? nullptr : &it->second); }
		m.rng = Rng(seed * 31u + 7u);
		m.prepared = true;
	}

	std::string Engine::Describe() const
	{
		const Impl& m = *impl_;
		double seconds = 0.0;
		size_t real = 0;
		for (const auto& c : m.clips)
		{
			seconds += double(c->Frames()) / kRate;
			real += (c->name.compare(0, 6, "synth/") != 0 && c->name.compare(0, 3, "ui/") != 0) ? 1 : 0;
		}
		std::string s = std::to_string(m.clips.size()) + " clips (" + std::to_string(real) + " recorded), " + std::to_string(int(seconds)) + " s, " + std::to_string(m.groups.size()) + " groups:";
		for (const auto& g : m.groups) { s += " " + g.first + "x" + std::to_string(g.second.size()); }
		return s;
	}
	bool Engine::HasClip(const std::string& name) const { return impl_->byName.count(name) != 0; }
	bool Engine::HasGroup(const std::string& prefix) const { auto it = impl_->groups.find(prefix); return it != impl_->groups.end() && !it->second.empty(); }
	float Engine::ClipSeconds(const std::string& name) const { const Clip* c = impl_->Find(name); return c ? float(c->Frames()) / float(kRate) : 0.0f; }
	float Engine::ClipRms(const std::string& name) const { const Clip* c = impl_->Find(name); return c ? c->rms : 0.0f; }

	void Engine::Begin()
	{
		Frame& f = impl_->building;
		f.haveListener = false;
		f.trains.clear();
		f.loops.clear();
		f.ClearEvents();
	}
	void Engine::SetListener(const Listener& l) { impl_->building.listener = l; impl_->building.haveListener = true; }
	void Engine::SetTrain(const TrainIn& t) { impl_->building.trains.push_back(t); }
	void Engine::Cue(uint32_t id, TrainCue cue) { impl_->building.cues.emplace_back(id, cue); }
	void Engine::SetLoop(uint64_t key, const LoopIn& l) { impl_->building.loops.emplace_back(key, l); }
	void Engine::Shot(const ShotIn& s) { impl_->building.shots.push_back(s); }
	void Engine::Ui(UiSound s, float g) { impl_->building.ui.emplace_back(s, g); }
	void Engine::SetBus(Bus b, float g) { impl_->building.bus[int(b)] = std::max(0.0f, g); }
	void Engine::SetMaster(float g) { impl_->building.master = std::max(0.0f, g); }
	void Engine::PlayMusic(std::shared_ptr<const Track> track, float fadeOut, float fadeIn)
	{
		Impl& m = *impl_;
		m.musicLock.Lock();
		m.musicMail = std::move(track);
		m.musicMailOut = std::max(0.0f, fadeOut);
		m.musicMailIn = std::max(0.0f, fadeIn);
		m.musicMailNew = true;
		m.musicLock.Unlock();
	}
	double Engine::MusicLeft() const { return impl_->musicMailNew.load() ? 1.0 : impl_->musicLeft.load(); }

	bool ParseTrack(const uint8_t* d, size_t size, Track& out, std::string* error)
	{
		auto fail = [&](const char* why) { if (error) { *error = out.name + ": " + why; } return false; };
		if (size < 44 || std::memcmp(d, "RIFF", 4) != 0 || std::memcmp(d + 8, "WAVE", 4) != 0) { return fail("not a WAV file"); }
		int format = 0, channels = 0, bits = 0;
		uint32_t rate = 0;
		const uint8_t* data = nullptr;
		size_t dataSize = 0;
		size_t at = 12;
		while (at + 8 <= size)
		{
			const uint32_t chunk = Rd32(d + at + 4);
			const uint8_t* body = d + at + 8;
			const size_t avail = std::min<size_t>(chunk, size - at - 8);
			if (std::memcmp(d + at, "fmt ", 4) == 0 && avail >= 16)
			{
				format = Rd16(body);
				channels = Rd16(body + 2);
				rate = Rd32(body + 4);
				bits = Rd16(body + 14);
				if (format == 0xFFFE && avail >= 26) { format = Rd16(body + 24); }
			}
			else if (std::memcmp(d + at, "data", 4) == 0) { data = body; dataSize = avail; }
			at += 8 + size_t(chunk) + (chunk & 1u);
		}
		if (!data || channels < 1 || channels > 2 || format != 1 || bits != 16) { return fail("not a 16-bit mono or stereo WAV"); }
		const size_t inFrames = dataSize / size_t(2 * channels);
		auto sample = [&](size_t f, int c) { return int16_t(Rd16(data + (f * size_t(channels) + size_t(channels == 2 ? c : 0)) * 2)); };
		if (rate == uint32_t(kRate) || rate == 0)
		{
			out.pcm.resize(inFrames * 2);
			for (size_t f = 0; f < inFrames; ++f) { out.pcm[2 * f] = sample(f, 0); out.pcm[2 * f + 1] = sample(f, 1); }
		}
		else
		{
			const double step = double(rate) / double(kRate);
			const size_t outFrames = size_t(double(inFrames) / step);
			out.pcm.resize(outFrames * 2);
			for (size_t f = 0; f < outFrames; ++f)
			{
				const double p = double(f) * step;
				const size_t i0 = std::min(size_t(p), inFrames - 1), i1 = std::min(i0 + 1, inFrames - 1);
				const float t = float(p - double(i0));
				for (int c = 0; c < 2; ++c) { out.pcm[2 * f + size_t(c)] = int16_t(float(sample(i0, c)) * (1 - t) + float(sample(i1, c)) * t); }
			}
		}
		return true;
	}
	void Engine::SetPaused(bool p) { impl_->building.paused = p; }

	bool Engine::SetTune(const std::string& n, float v)
	{
		Tune& t = tuneGame_;
		struct F { const char* name; float* at; };
		const F fields[] = {
			{ "train", &t.train }, { "chuff", &t.chuff }, { "joints", &t.joints }, { "rumble", &t.rumble }, { "whistle", &t.whistle },
			{ "valve", &t.valve }, { "brakes", &t.brakes }, { "clanks", &t.clanks }, { "doors", &t.doors }, { "bridge", &t.bridge },
			{ "doppler", &t.doppler }, { "reverb", &t.reverb }, { "reverb_seconds", &t.reverbSeconds }, { "train_ref", &t.trainRef },
			{ "joint_spacing", &t.jointSpacing }, { "limit", &t.limit }, { "pause_cutoff", &t.pauseCutoff }, { "pause_gain", &t.pauseGain },
			{ "ui", &t.ui }, { "hover", &t.hover }, { "diesel", &t.diesel }, { "electric", &t.electric },
		};
		for (const F& f : fields) { if (n == f.name) { *f.at = v; return true; } }
		return false;
	}

	void Engine::Commit()
	{
		Impl& m = *impl_;
		m.building.tune = tuneGame_;
		m.building.valid = true;
		m.lock.Lock();
		if (m.pendingNew)
		{
			// Not taken yet: the new picture replaces the old, the events of both are kept.
			for (auto& c : m.pending.cues) { m.building.cues.push_back(c); }
			for (auto& s : m.pending.shots) { m.building.shots.push_back(std::move(s)); }
			for (auto& u : m.pending.ui) { m.building.ui.push_back(u); }
			if (!m.building.haveListener && m.pending.haveListener) { m.building.listener = m.pending.listener; m.building.haveListener = true; }
		}
		std::swap(m.pending, m.building);
		m.pendingNew = true;
		m.lock.Unlock();
	}

	void Engine::Render(float* stereo, int frames)
	{
		Impl& m = *impl_;
		if (!m.prepared) { std::memset(stereo, 0, sizeof(float) * size_t(frames) * 2); return; }
		int done = 0;
		while (done < frames)
		{
			if (m.pendingNew)
			{
				m.lock.Lock();
				if (m.pendingNew) { std::swap(m.cur, m.pending); m.pendingNew = false; }
				m.lock.Unlock();
				if (m.cur.valid) { m.Apply(m.cur); }
			}
			// Whole blocks; a partial tail is rendered into scratch and kept for the next call.
			if (m.tailLeft > 0)
			{
				const int take = std::min(m.tailLeft, frames - done);
				std::memcpy(stereo + size_t(done) * 2, m.tail + size_t(kBlock - m.tailLeft) * 2, sizeof(float) * size_t(take) * 2);
				m.tailLeft -= take;
				done += take;
				continue;
			}
			if (frames - done >= kBlock)
			{
				m.RenderBlock(stereo + size_t(done) * 2);
				done += kBlock;
			}
			else
			{
				m.RenderBlock(m.tail);
				m.tailLeft = kBlock;
			}
		}
	}

	void Engine::RenderStems(float* stereo, float* effects, float* ambience, int frames)
	{
		Impl& m = *impl_;
		if (!m.prepared || m.tailLeft > 0 || frames % kBlock != 0) { Render(stereo, frames); std::memset(effects, 0, sizeof(float) * size_t(frames) * 2); std::memset(ambience, 0, sizeof(float) * size_t(frames) * 2); return; }
		for (int done = 0; done < frames; done += kBlock)
		{
			m.stemFx = effects + size_t(done) * 2;
			m.stemAmb = ambience + size_t(done) * 2;
			Render(stereo + size_t(done) * 2, kBlock);
		}
		m.stemFx = m.stemAmb = nullptr;
	}

	Engine::Stats Engine::TakeStats()
	{
		Impl& m = *impl_;
		Stats s;
		s.voices = m.statVoices.load();
		s.loops = m.statLoops.load();
		s.trains = m.statTrains.load();
		s.peak = m.statPeak.exchange(0.0f);
		s.minLimiterGain = m.statLim.exchange(1.0f);
		s.maxBend = m.statBend.exchange(0.0f);
		s.renderedSeconds = m.clock;
		return s;
	}
}
