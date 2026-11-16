// The sounds made from nothing (WbAudioDsp.h): the interface's, building track, and stand-ins for
// recordings the game does not have (a missing set falls back to these and the log says so).
//
// The interface's sounds follow the interface: small, crisp, quiet, era-neutral. No cartoon
// "boing", no cash register: soft ticks, short airy sweeps, a two-note confirmation, a three-note
// mallet for the news. Every level here is the clip's own; the mixer's interface bus and the
// player's setting scale them.
#include "WbAudioDsp.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace wba
{
	namespace
	{
		constexpr double kTau = 6.28318530717958647692;
		inline float Db(float db) { return std::pow(10.0f, db / 20.0f); }

		struct Noise
		{
			uint32_t s;
			explicit Noise(uint32_t seed) : s(seed * 747796405u + 2891336453u) {}
			float Next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(s >> 8) * (2.0f / 16777216.0f) - 1.0f; }
		};

		/** Two-pole resonator: a decaying sinusoid when struck. */
		struct Res
		{
			double a1 = 0, a2 = 0, y1 = 0, y2 = 0, gain = 1;
			Res(double hz, double decaySeconds, double g)
			{
				const double r = std::exp(-1.0 / (decaySeconds * kRate));
				a1 = 2.0 * r * std::cos(kTau * hz / kRate);
				a2 = -r * r;
				gain = g;
			}
			float Run(float x)
			{
				const double y = x * gain + a1 * y1 + a2 * y2;
				y2 = y1; y1 = y;
				return float(y);
			}
		};

		struct OnePole
		{
			float c = 1, z = 0;
			void Lp(double hz) { c = float(1.0 - std::exp(-kTau * hz / kRate)); }
			float Run(float x) { z += (x - z) * c; return z; }
		};

		Clip Make(const char* name, double seconds)
		{
			Clip c;
			c.name = name;
			c.channels = 1;
			c.pcm.assign(size_t(seconds * kRate), 0.0f);
			return c;
		}

		void Normalise(Clip& c, float peakTarget)
		{
			float p = 0.0f;
			for (float v : c.pcm) { p = std::fmax(p, std::fabs(v)); }
			if (p > 1e-9f) { for (float& v : c.pcm) { v *= peakTarget / p; } }
		}

		/** Short fades at both ends so nothing clicks. */
		void Edges(Clip& c, double inS, double outS)
		{
			const size_t n = c.pcm.size();
			const size_t a = std::min(n, size_t(inS * kRate)), b = std::min(n, size_t(outS * kRate));
			for (size_t i = 0; i < a; ++i) { c.pcm[i] *= float(i) / float(a); }
			for (size_t i = 0; i < b; ++i) { c.pcm[n - 1 - i] *= float(i) / float(b); }
		}

		/** A sine with an exponential decay and a soft attack. */
		void Tone(Clip& c, double at, double hz, double amp, double attack, double decay, double glideTo = 0.0)
		{
			const size_t start = size_t(at * kRate);
			double ph = 0.0;
			for (size_t i = start; i < c.pcm.size(); ++i)
			{
				const double t = double(i - start) / kRate;
				const double env = (t < attack ? t / attack : 1.0) * std::exp(-(t > attack ? t - attack : 0.0) / decay);
				if (env < 1e-5 && t > attack) { break; }
				const double f = glideTo > 0.0 ? hz + (glideTo - hz) * std::min(1.0, t / (attack + decay)) : hz;
				ph += kTau * f / kRate;
				c.pcm[i] += float(amp * env * std::sin(ph));
			}
		}

		/** A noise burst through a band, with an attack and a decay. */
		void Burst(Clip& c, Noise& n, double at, double lowHz, double highHz, double amp, double attack, double decay)
		{
			OnePole lo, hi;
			lo.Lp(highHz);
			hi.Lp(lowHz);
			const size_t start = size_t(at * kRate);
			for (size_t i = start; i < c.pcm.size(); ++i)
			{
				const double t = double(i - start) / kRate;
				const double env = (t < attack ? t / attack : 1.0) * std::exp(-(t > attack ? t - attack : 0.0) / decay);
				if (env < 1e-5 && t > attack) { break; }
				const float x = lo.Run(n.Next());
				const float band = x - hi.Run(x);
				c.pcm[i] += float(amp * env) * band;
			}
		}

		/** A band of noise that sweeps from one centre to another under a Hann window (the windows' sweeps). */
		void Sweep(Clip& c, Noise& n, double at, double len, double fromHz, double toHz, double q, double amp)
		{
			double z1 = 0, z2 = 0;
			const size_t start = size_t(at * kRate), count = size_t(len * kRate);
			for (size_t k = 0; k < count && start + k < c.pcm.size(); ++k)
			{
				const double u = double(k) / double(count);
				const double hz = fromHz * std::pow(toHz / fromHz, u);
				const double w = kTau * hz / kRate, al = std::sin(w) / (2.0 * q), cs = std::cos(w);
				const double b0 = al / (1 + al), a1 = -2 * cs / (1 + al), a2 = (1 - al) / (1 + al);
				const double x = n.Next();
				const double y = b0 * x + z1;
				z1 = -a1 * y + z2 - b0 * 0.0;
				z2 = -b0 * x - a2 * y;
				const double win = 0.5 - 0.5 * std::cos(kTau * u);
				c.pcm[start + k] += float(amp * win * y);
			}
		}

		/** Struck metal: a few inharmonic modes. */
		void Strike(Clip& c, Noise& n, double at, const double* hz, const double* decay, const double* amp, int modes, double hit)
		{
			std::vector<Res> rs;
			for (int m = 0; m < modes; ++m) { rs.emplace_back(hz[m], decay[m], amp[m]); }
			const size_t start = size_t(at * kRate);
			OnePole lp;
			lp.Lp(5000.0);
			for (size_t i = start; i < c.pcm.size(); ++i)
			{
				const double t = double(i - start) / kRate;
				const float exc = t < 0.003 ? lp.Run(n.Next()) * float(hit) : 0.0f;
				float y = 0.0f;
				for (Res& r : rs) { y += r.Run(exc); }
				c.pcm[i] += y;
				if (t > 1.5) { break; }
			}
		}
	}

	void MakeSynthClips(std::vector<Clip>& out, uint32_t seed)
	{
		Noise n(seed);

		// ---------------------------------------------------------------- the interface
		{
			Clip c = Make("ui/hover", 0.03);
			Tone(c, 0.0, 3150.0, 1.0, 0.0008, 0.0045);
			Burst(c, n, 0.0, 3000.0, 9000.0, 0.25, 0.0004, 0.0015);
			Normalise(c, Db(-34.0f));
			Edges(c, 0.0005, 0.004);
			out.push_back(std::move(c));
		}
		for (int k = 0; k < 3; ++k)
		{
			char name[32];
			std::snprintf(name, sizeof(name), "ui/click_%d", k + 1);
			Clip c = Make(name, 0.05);
			Burst(c, n, 0.0, 2500.0, 11000.0, 1.0, 0.0003, 0.0014);
			Tone(c, 0.0, 1850.0 + 160.0 * k, 0.55, 0.0006, 0.009);
			Tone(c, 0.0, 640.0 + 25.0 * k, 0.35, 0.0008, 0.006);
			Normalise(c, Db(-21.0f));
			Edges(c, 0.0003, 0.01);
			out.push_back(std::move(c));
		}
		{
			Clip c = Make("ui/open", 0.2);
			Sweep(c, n, 0.0, 0.11, 380.0, 2600.0, 1.6, 1.0);
			Tone(c, 0.012, 880.0, 0.28, 0.004, 0.06);
			Tone(c, 0.040, 1320.0, 0.22, 0.004, 0.07);
			Normalise(c, Db(-24.0f));
			Edges(c, 0.001, 0.03);
			out.push_back(std::move(c));
		}
		{
			Clip c = Make("ui/close", 0.16);
			Sweep(c, n, 0.0, 0.085, 2200.0, 420.0, 1.6, 1.0);
			Tone(c, 0.006, 1180.0, 0.22, 0.003, 0.04, 760.0);
			Normalise(c, Db(-26.0f));
			Edges(c, 0.001, 0.03);
			out.push_back(std::move(c));
		}
		{
			Clip c = Make("ui/tool", 0.09);
			Burst(c, n, 0.0, 2500.0, 10000.0, 0.8, 0.0003, 0.0012);
			Tone(c, 0.0, 2450.0, 0.45, 0.0005, 0.008);
			Burst(c, n, 0.028, 3000.0, 11000.0, 0.6, 0.0003, 0.0012);
			Tone(c, 0.028, 3280.0, 0.38, 0.0005, 0.008);
			Tone(c, 0.0, 420.0, 0.3, 0.001, 0.012);
			Normalise(c, Db(-22.0f));
			Edges(c, 0.0003, 0.015);
			out.push_back(std::move(c));
		}
		{
			Clip c = Make("ui/confirm", 0.36);
			Tone(c, 0.0, 784.0, 0.5, 0.006, 0.09);
			Tone(c, 0.0, 1568.0, 0.08, 0.006, 0.05);
			Tone(c, 0.075, 1046.5, 0.5, 0.006, 0.12);
			Tone(c, 0.075, 2093.0, 0.07, 0.006, 0.06);
			Normalise(c, Db(-25.0f));
			Edges(c, 0.001, 0.05);
			out.push_back(std::move(c));
		}
		{
			Clip c = Make("ui/warn", 0.3);
			Tone(c, 0.0, 440.0, 0.5, 0.008, 0.07);
			Tone(c, 0.0, 443.0, 0.25, 0.008, 0.07);
			Tone(c, 0.11, 349.2, 0.5, 0.008, 0.08);
			Tone(c, 0.11, 351.5, 0.25, 0.008, 0.08);
			Normalise(c, Db(-25.0f));
			Edges(c, 0.001, 0.05);
			out.push_back(std::move(c));
		}
		// space (audio, night 4): the launch's countdown, a soft electronic beep a second and a longer tone at zero
		{
			Clip c = Make("space/beep", 0.32);
			Tone(c, 0.0, 1046.5, 0.5, 0.005, 0.07);
			Tone(c, 0.0, 2093.0, 0.06, 0.005, 0.03);
			Tone(c, 0.0, 1049.0, 0.2, 0.005, 0.07);
			Normalise(c, Db(-20.0f));
			Edges(c, 0.001, 0.05);
			out.push_back(std::move(c));
		}
		{
			Clip c = Make("space/beep_long", 2.2);
			Tone(c, 0.0, 1046.5, 0.5, 0.008, 0.55);
			Tone(c, 0.0, 2093.0, 0.05, 0.008, 0.2);
			Tone(c, 0.0, 1049.0, 0.2, 0.008, 0.55);
			Tone(c, 0.0, 523.25, 0.18, 0.02, 0.5);
			Normalise(c, Db(-18.0f));
			Edges(c, 0.001, 0.2);
			out.push_back(std::move(c));
		}
		{
			// A soft mallet, three notes rising: the partials of a bar (1, 2.76, 5.4), the upper ones short.
			Clip c = Make("ui/news", 0.8);
			const double notes[3] = { 587.3, 880.0, 1174.7 };
			for (int k = 0; k < 3; ++k)
			{
				const double at = 0.095 * k;
				Tone(c, at, notes[k], 0.5, 0.003, 0.22);
				Tone(c, at, notes[k] * 2.76, 0.09, 0.002, 0.05);
				Tone(c, at, notes[k] * 5.4, 0.025, 0.001, 0.02);
			}
			Normalise(c, Db(-22.0f));
			Edges(c, 0.001, 0.12);
			out.push_back(std::move(c));
		}
		{
			// Money: two small, soft, slightly inharmonic strikes, a fifth apart. Not a till.
			Clip c = Make("ui/money", 0.45);
			const double a[3] = { 1318.5, 1318.5 * 2.32, 1318.5 * 4.1 }, ad[3] = { 0.12, 0.05, 0.025 }, aa[3] = { 0.5, 0.12, 0.05 };
			const double b[3] = { 1975.5, 1975.5 * 2.32, 1975.5 * 4.1 }, bd[3] = { 0.16, 0.05, 0.02 }, ba[3] = { 0.42, 0.1, 0.04 };
			for (int m = 0; m < 3; ++m)
			{
				Tone(c, 0.0, a[m], aa[m], 0.0015, ad[m]);
				Tone(c, 0.06, b[m], ba[m], 0.0015, bd[m]);
			}
			Normalise(c, Db(-25.0f));
			Edges(c, 0.0005, 0.08);
			out.push_back(std::move(c));
		}
		{
			Clip c = Make("ui/tick", 0.025);
			Burst(c, n, 0.0, 4000.0, 12000.0, 0.7, 0.0002, 0.0008);
			Tone(c, 0.0, 2800.0, 0.4, 0.0003, 0.004);
			Normalise(c, Db(-32.0f));
			Edges(c, 0.0002, 0.006);
			out.push_back(std::move(c));
		}

		// ---------------------------------------------------------------- building track: rails set down on ballast
		for (int k = 0; k < 4; ++k)
		{
			char name[32];
			std::snprintf(name, sizeof(name), "build/thump_%d", k + 1);
			Clip c = Make(name, 0.45);
			Tone(c, 0.0, 92.0 - 6.0 * k, 1.0, 0.002, 0.09, 52.0);
			Tone(c, 0.0, 180.0 + 9.0 * k, 0.3, 0.001, 0.035);
			// the ballast: a scatter of small stones settling
			for (int g = 0; g < 14; ++g)
			{
				const double at = 0.004 + 0.006 * g + 0.004 * n.Next();
				Burst(c, n, std::max(0.0, at), 900.0, 4200.0, 0.22 * std::exp(-g * 0.14), 0.0004, 0.006);
			}
			// the rail itself, faintly
			const double hz[3] = { 1830.0 + 40.0 * k, 2960.0, 4380.0 }, dec[3] = { 0.07, 0.04, 0.025 }, amp[3] = { 0.012, 0.007, 0.004 };
			Strike(c, n, 0.002, hz, dec, amp, 3, 1.0);
			Normalise(c, Db(-14.0f));
			Edges(c, 0.0005, 0.08);
			out.push_back(std::move(c));
		}
		for (int k = 0; k < 2; ++k)
		{
			char name[32];
			std::snprintf(name, sizeof(name), "build/remove_%d", k + 1);
			Clip c = Make(name, 0.4);
			Tone(c, 0.0, 130.0 + 10.0 * k, 0.7, 0.002, 0.05, 90.0);
			const double hz[4] = { 610.0, 1475.0, 2390.0, 3610.0 }, dec[4] = { 0.06, 0.05, 0.035, 0.02 }, amp[4] = { 0.02, 0.016, 0.01, 0.006 };
			Strike(c, n, 0.0, hz, dec, amp, 4, 1.0);
			Strike(c, n, 0.07, hz, dec, amp, 4, 0.6);
			Burst(c, n, 0.0, 700.0, 4000.0, 0.25, 0.001, 0.03);
			Normalise(c, Db(-16.0f));
			Edges(c, 0.0005, 0.06);
			out.push_back(std::move(c));
		}

		// ---------------------------------------------------------------- stand-ins for the railway
		for (int k = 0; k < 8; ++k)
		{
			char name[32];
			std::snprintf(name, sizeof(name), "synth/chuff_%02d", k + 1);
			Clip c = Make(name, 0.6);
			Burst(c, n, 0.0, 250.0 + 30.0 * k, 2200.0 + 150.0 * k, 1.0, 0.004, 0.075 + 0.01 * (k % 3));
			Burst(c, n, 0.0, 40.0, 220.0, 0.9, 0.006, 0.06);
			Burst(c, n, 0.02, 2500.0, 7000.0, 0.15, 0.01, 0.06);
			Normalise(c, Db(-3.0f));
			Edges(c, 0.001, 0.05);
			out.push_back(std::move(c));
		}
		for (int k = 0; k < 6; ++k)
		{
			char name[32];
			std::snprintf(name, sizeof(name), "synth/joint_%02d", k + 1);
			Clip c = Make(name, 0.3);
			const double hz[4] = { 105.0 + 6.0 * k, 1290.0 + 35.0 * k, 2110.0, 3420.0 - 40.0 * k }, dec[4] = { 0.05, 0.025, 0.018, 0.012 }, amp[4] = { 0.06, 0.012, 0.008, 0.005 };
			Strike(c, n, 0.0, hz, dec, amp, 4, 1.0);
			Burst(c, n, 0.0, 600.0, 5000.0, 0.35, 0.0005, 0.006);
			Normalise(c, Db(-4.0f));
			Edges(c, 0.0003, 0.04);
			out.push_back(std::move(c));
		}
		for (int k = 0; k < 4; ++k)
		{
			char name[32];
			std::snprintf(name, sizeof(name), "synth/clank_%02d", k + 1);
			Clip c = Make(name, 0.6);
			const double hz[5] = { 212.0 + 11.0 * k, 563.0, 1012.0 + 27.0 * k, 1790.0, 2610.0 }, dec[5] = { 0.16, 0.12, 0.08, 0.05, 0.03 }, amp[5] = { 0.03, 0.02, 0.014, 0.009, 0.005 };
			Strike(c, n, 0.0, hz, dec, amp, 5, 1.0);
			Burst(c, n, 0.0, 120.0, 2500.0, 0.4, 0.001, 0.02);
			Normalise(c, Db(-4.0f));
			Edges(c, 0.0003, 0.08);
			out.push_back(std::move(c));
		}
		for (int k = 0; k < 3; ++k)
		{
			char name[32];
			std::snprintf(name, sizeof(name), "synth/drain_%02d", k + 1);
			Clip c = Make(name, 0.7);
			Burst(c, n, 0.0, 450.0, 9000.0, 1.0, 0.015, 0.16);
			Normalise(c, Db(-5.0f));
			Edges(c, 0.001, 0.08);
			out.push_back(std::move(c));
		}
		{
			Clip c = Make("synth/release", 1.0);
			Burst(c, n, 0.0, 1400.0, 9000.0, 1.0, 0.02, 0.28);
			Normalise(c, Db(-8.0f));
			Edges(c, 0.001, 0.15);
			out.push_back(std::move(c));
		}
		{
			// The guard's pea whistle: a trill around 2.6 kHz.
			Clip c = Make("synth/guard_whistle", 1.1);
			double ph = 0.0;
			for (size_t i = 0; i < c.pcm.size(); ++i)
			{
				const double t = double(i) / kRate;
				const double env = std::min(1.0, t / 0.03) * std::min(1.0, (1.0 - t) / 0.12);
				const double trill = 0.5 + 0.5 * std::sin(kTau * 24.0 * t);
				ph += kTau * (2620.0 + 90.0 * trill) / kRate;
				c.pcm[i] = float(std::max(0.0, env) * (0.6 + 0.4 * trill) * std::sin(ph));
			}
			Burst(c, n, 0.0, 2000.0, 6000.0, 0.08, 0.03, 0.8);
			Normalise(c, Db(-6.0f));
			Edges(c, 0.003, 0.1);
			out.push_back(std::move(c));
		}
		{
			// A steam whistle stand-in: a chime of three partials, a breath of steam, a slight waver.
			Clip c = Make("synth/whistle", 1.9);
			double p1 = 0, p2 = 0, p3 = 0;
			for (size_t i = 0; i < c.pcm.size(); ++i)
			{
				const double t = double(i) / kRate;
				const double env = std::min(1.0, t / 0.08) * std::min(1.0, std::max(0.0, (1.9 - t) / 0.3));
				const double wv = 1.0 + 0.004 * std::sin(kTau * 5.3 * t);
				p1 += kTau * 1085.0 * wv / kRate; p2 += kTau * 2170.0 * wv / kRate; p3 += kTau * 3255.0 * wv / kRate;
				c.pcm[i] = float(env * (0.7 * std::sin(p1) + 0.22 * std::sin(p2) + 0.08 * std::sin(p3)));
			}
			Burst(c, n, 0.0, 1500.0, 8000.0, 0.12, 0.05, 1.5);
			Normalise(c, Db(-4.0f));
			Edges(c, 0.003, 0.2);
			out.push_back(std::move(c));
		}
		{
			// Steam hiss and the safety valves, as loops (the loop seam is a crossfade).
			for (int k = 0; k < 2; ++k)
			{
				Clip c = Make(k == 0 ? "synth/hiss_loop" : "synth/valve_loop", 4.0);
				OnePole lo, hi;
				lo.Lp(k == 0 ? 7000.0 : 9000.0);
				hi.Lp(k == 0 ? 2200.0 : 900.0);
				for (float& v : c.pcm) { const float x = lo.Run(n.Next()); v = x - hi.Run(x); }
				const size_t len = c.pcm.size(), xf = size_t(0.5 * kRate);
				for (size_t i = 0; i < xf; ++i)
				{
					const float t = float(i) / float(xf);
					c.pcm[i] = c.pcm[i] * std::sqrt(t) + c.pcm[len - xf + i] * std::sqrt(1.0f - t);
				}
				c.pcm.resize(len - xf);
				Normalise(c, Db(k == 0 ? -12.0f : -6.0f));
				out.push_back(std::move(c));
			}
		}
	}
}
