// ============================================================================
//  Pulsar VCO  -  program card for the Music Thing Modular Workshop System
//                 Computer (RP2040) using ComputerCard.h
//
//  Pulsar synthesis (Curtis Roads, "Microsound", pp. 137-157):
//  a short grain ("pulsaret") is replayed once per fundamental period and
//  followed by silence. The pulsaret speed ("formant") sets the timbre
//  independently of the pitch ("fundamental").
//
//  CONTROLS
//  --------------------------------------------------------------------------
//  Switch UP / DOWN  = Page A (performance)
//     Main  : fundamental frequency 20 Hz .. 16 kHz (exponential)
//     X     : waveform morph  sine -> triangle -> saw
//     Y     : formant frequency 20 Hz .. 16 kHz (independent of fundamental)
//  Switch MIDDLE     = Page B (pulsaret shaping / masking)
//     Main  : number of pulsarets masked (0..N) within each group of N
//     X     : window  rectangular | linear attack | linear decay | gaussian
//     Y     : N = size of the masking group, 0..99
//
//  CV In 1 : 1 V/Oct offset to fundamental
//  CV In 2 : 1 V/Oct offset to formant frequency (Y knob, page A)
//  Audio Out 1 : pulsar VCO
//  Audio Out 2 : same pulsar VCO, one octave below
//  LED 0/1 : output level of Audio Out 1/2
//  LED 2   : fundamental (pulsaret trigger) flash
//  LED 3   : masked-pulsaret flash
//  LED 4   : page B active
//  LED 5   : at least one knob is "locked" waiting for pickup (see below)
//
//  Knob pickup: after a page change a knob does not change its parameter
//  until it passes (or comes close to) the stored value, so flipping the
//  switch never makes the sound jump.
//
//  REAL-TIME RULES
//  ProcessSample() runs at 48 kHz: integer / fixed-point only, no float,
//  no 64-bit math, no divisions, no heap. Floating point is used ONLY in the
//  constructor to build the lookup tables.
// ============================================================================

#include "ComputerCard.h"
#include <cmath>
#include <cstdint>

// ---- Build-time options -----------------------------------------------------
// 0: formant frequency is independent of the fundamental (default)
// 1: formant = fundamental pitch + Y-knob offset (0..9.6 octaves above)
#ifndef FORMANT_FOLLOWS_FUNDAMENTAL
#define FORMANT_FOLLOWS_FUNDAMENTAL 0
#endif
// 0: Audio Out 2 keeps the same formant as Out 1 (only the pitch drops 1 oct)
// 1: Audio Out 2 also halves the pulsaret rate (whole sound 1 oct lower)
#ifndef SUB_HALVES_FORMANT
#define SUB_HALVES_FORMANT 0
#endif

namespace
{
	// 20 Hz expressed as a 32-bit phase increment at 48 kHz: 20 * 2^32 / 48000
	constexpr uint32_t BASE_INC_20HZ = 1789570u;
	// log2(16000/20) = 9.6439 octaves in Q12 octaves (x4096)
	constexpr int32_t PITCH_MAX_Q12 = 39501;
	// +-2048 counts ~ +-6 V  ->  341.33 counts/V  ->  4096/341.33 = 12 Q12-oct/count
	constexpr int32_t CV_TO_Q12 = 12;
	// knob pickup tolerance (of 4095)
	constexpr int32_t PICKUP_WINDOW = 40;
	// switch debounce (samples, ~2.7 ms)
	constexpr int SWITCH_DEBOUNCE = 128;
}

class PulsarVCO : public ComputerCard
{
	// ---- Lookup tables (built once in the constructor) ----------------------
	int16_t  sineTab[513];   // Q15 sine, 512 + 1 guard point
	uint16_t gaussTab[257];  // Q15 gaussian window, 256 + 1 guard point
	uint32_t exp2Tab[257];   // Q16 2^(i/256), 256 + 1 guard point

	// ---- One pulsar oscillator ---------------------------------------------
	struct Pulsar
	{
		uint32_t phF = 0;      // fundamental phase accumulator
		uint32_t phP = 0;      // pulsaret phase accumulator
		uint16_t maskAcc = 0;  // Bresenham accumulator for masking
		bool     active = false;
		bool     trig = false; // set on the sample the fundamental wraps
		bool     masked = false;
	};
	Pulsar eng[2];

	// ---- Parameters with knob pickup ---------------------------------------
	// 0 freq, 1 morph, 2 formant | 3 mask count, 4 window, 5 mask range
	int16_t val[6];
	bool    locked[6];
	int8_t  lastSign[6];
	bool    pageB = false;
	bool    inited = false;
	int     swCount = 0;

	// smoothed knobs (<<8) for pitch / formant
	int32_t sFreq = 0, sForm = 0;

	// LED state
	int32_t  peak[2] = {0, 0};
	int32_t  flashTrig = 0, flashMask = 0;
	uint32_t ledDiv = 0;

public:
	PulsarVCO()
	{
		for (int i = 0; i < 513; i++)
			sineTab[i] = (int16_t)lroundf(32767.0f * sinf(6.28318530718f * (float)i / 512.0f));

		for (int i = 0; i < 257; i++)
		{
			float x = ((float)i / 256.0f - 0.5f) / 0.15f;  // sigma = 0.15 of the pulsaret
			float g = expf(-0.5f * x * x);
			gaussTab[i] = (uint16_t)lroundf(32768.0f * g);
		}

		for (int i = 0; i < 257; i++)
			exp2Tab[i] = (uint32_t)lroundf(65536.0f * exp2f((float)i / 256.0f));

		for (int i = 0; i < 6; i++) { val[i] = 0; locked[i] = false; lastSign[i] = 1; }
	}

	// ========================================================================
	virtual void ProcessSample() override
	{
		const int32_t kMain = KnobVal(Knob::Main);
		const int32_t kX    = KnobVal(Knob::X);
		const int32_t kY    = KnobVal(Knob::Y);
		const int32_t knobs[3] = {kMain, kX, kY};

		// ---- first-call initialisation --------------------------------------
		if (!inited)
		{
			inited = true;
			val[0] = kMain; val[1] = kX; val[2] = kY;
			val[3] = 0; val[4] = 0; val[5] = 0;   // no masking, rectangular window
			sFreq = kMain << 8;
			sForm = kY << 8;
			if (SwitchVal() == Switch::Middle) EnterPage(true, knobs);
		}

		// ---- page selection (debounced) -------------------------------------
		const bool wantB = (SwitchVal() == Switch::Middle);
		if (wantB != pageB)
		{
			if (++swCount > SWITCH_DEBOUNCE) { swCount = 0; EnterPage(wantB, knobs); }
		}
		else swCount = 0;

		// ---- knob tracking with pickup --------------------------------------
		const int base = pageB ? 3 : 0;
		bool anyLocked = false;
		for (int i = 0; i < 3; i++)
		{
			Track(base + i, knobs[i]);
			anyLocked |= locked[base + i];
		}

		// ---- pitch & formant (Q12 octaves above 20 Hz) ----------------------
		sFreq += ((((int32_t)val[0]) << 8) - sFreq) >> 5;   // light smoothing, avoids zipper
		sForm += ((((int32_t)val[2]) << 8) - sForm) >> 5;

		int32_t pF = (int32_t)(((uint32_t)(sFreq >> 4) * (uint32_t)PITCH_MAX_Q12) >> 16);
		int32_t pM = (int32_t)(((uint32_t)(sForm >> 4) * (uint32_t)PITCH_MAX_Q12) >> 16);

		pF += (int32_t)CVIn1() * CV_TO_Q12;
		pM += (int32_t)CVIn2() * CV_TO_Q12;
#if FORMANT_FOLLOWS_FUNDAMENTAL
		pM += pF;
#endif
		const uint32_t incF = Q12ToInc(pF);
		const uint32_t incP = Q12ToInc(pM);

		// ---- morph / window / mask parameters -------------------------------
		const int32_t m     = (int32_t)val[1] * 2;      // 0 .. 8190
		const int32_t seg   = m >> 12;                  // 0: sine->tri, 1: tri->saw
		const int32_t frac  = m & 4095;
		const uint32_t win  = (uint32_t)val[4] >> 10;   // 0..3
		const uint32_t maskN = ((uint32_t)val[5] * 100u) >> 12;           // 0..99
		const uint32_t maskM = ((uint32_t)val[3] * (maskN + 1u)) >> 12;   // 0..N

		// ---- the two oscillators --------------------------------------------
		const int32_t o1 = Render(eng[0], incF,      incP,
		                          seg, frac, win, maskN, maskM);
#if SUB_HALVES_FORMANT
		const int32_t o2 = Render(eng[1], incF >> 1, incP >> 1,
		                          seg, frac, win, maskN, maskM);
#else
		const int32_t o2 = Render(eng[1], incF >> 1, incP,
		                          seg, frac, win, maskN, maskM);
#endif
		AudioOut1((int16_t)o1);
		AudioOut2((int16_t)o2);

		// ---- LEDs (updated every 16 samples) --------------------------------
		const int32_t a1 = o1 < 0 ? -o1 : o1;
		const int32_t a2 = o2 < 0 ? -o2 : o2;
		peak[0] = (a1 > peak[0]) ? a1 : peak[0] - ((peak[0] >> 11) + 1);
		peak[1] = (a2 > peak[1]) ? a2 : peak[1] - ((peak[1] >> 11) + 1);
		if (peak[0] < 0) peak[0] = 0;
		if (peak[1] < 0) peak[1] = 0;
		if (eng[0].trig)                   flashTrig = 4095;
		if (eng[0].trig && eng[0].masked)  flashMask = 4095;
		if (flashTrig > 0) flashTrig -= 8; else flashTrig = 0;
		if (flashMask > 0) flashMask -= 8; else flashMask = 0;

		if ((ledDiv++ & 15u) == 0)
		{
			LedBrightness(0, (uint16_t)(peak[0] * 2));
			LedBrightness(1, (uint16_t)(peak[1] * 2));
			LedBrightness(2, (uint16_t)flashTrig);
			LedBrightness(3, (uint16_t)flashMask);
			LedBrightness(4, pageB ? 4095 : 0);
			LedBrightness(5, anyLocked ? 4095 : 0);
		}
	}

private:
	// ---- Page change: lock the knobs until they pick up stored values --------
	void EnterPage(bool toB, const int32_t* knobs)
	{
		pageB = toB;
		const int base = toB ? 3 : 0;
		for (int i = 0; i < 3; i++)
		{
			const int32_t d  = knobs[i] - (int32_t)val[base + i];
			const int32_t ad = d < 0 ? -d : d;
			locked[base + i]   = (ad > PICKUP_WINDOW);
			lastSign[base + i] = (d >= 0) ? 1 : -1;
		}
	}

	inline void Track(int idx, int32_t k)
	{
		if (locked[idx])
		{
			const int32_t d  = k - (int32_t)val[idx];
			const int32_t ad = d < 0 ? -d : d;
			const int8_t  s  = (d >= 0) ? 1 : -1;
			if (ad <= PICKUP_WINDOW || s != lastSign[idx]) locked[idx] = false;  // picked up / crossed
			else lastSign[idx] = s;
		}
		if (!locked[idx]) val[idx] = (int16_t)k;
	}

	// ---- Q12 octaves above 20 Hz -> 32-bit phase increment --------------------
	inline uint32_t Q12ToInc(int32_t p) const
	{
		if (p < 0) p = 0;
		if (p > PITCH_MAX_Q12) p = PITCH_MAX_Q12;
		const uint32_t oct = (uint32_t)p >> 12;
		const uint32_t fr  = (uint32_t)p & 4095u;
		const uint32_t i   = fr >> 4;
		const uint32_t f   = fr & 15u;
		const uint32_t t0  = exp2Tab[i];
		const uint32_t t1  = exp2Tab[i + 1];
		const uint32_t mant = t0 + (((t1 - t0) * f) >> 4);        // Q16, 1.0 .. 2.0
		// (BASE/64 * mant) >> 10  ==  BASE * mant / 65536, with no overflow
		return ((((BASE_INC_20HZ >> 6) * mant) >> 10)) << oct;
	}

	// ---- single-cycle waveforms, phase = 32-bit, result = Q15 -------------------
	inline int32_t Sine(uint32_t ph) const
	{
		const uint32_t idx = ph >> 23;                       // 0..511
		const int32_t  fr  = (int32_t)((ph >> 7) & 0xFFFFu); // 16-bit fraction
		const int32_t  s0  = sineTab[idx];
		const int32_t  s1  = sineTab[idx + 1];
		return s0 + (((s1 - s0) * fr) >> 16);
	}

	static inline int32_t Tri(uint32_t ph)
	{
		const int32_t x = (int32_t)(ph >> 16);               // 0..65535
		int32_t v;
		if (x < 16384)      v = 2 * x;                       // 0 -> +1
		else if (x < 49152) v = 65534 - 2 * x;               // +1 -> -1
		else                v = 2 * x - 131070;              // -1 -> 0
		return v > 32767 ? 32767 : (v < -32767 ? -32767 : v);
	}

	static inline int32_t Saw(uint32_t ph)
	{
		return (int32_t)(int16_t)(ph >> 16);                 // 0 -> +1, jump, -1 -> 0
	}

	// ---- window, Q15 (0..32768) ------------------------------------------------
	inline int32_t Window(uint32_t sel, uint32_t ph) const
	{
		const uint32_t w16 = ph >> 16;
		switch (sel)
		{
			case 0:  return 32768;                              // rectangular
			case 1:  return (int32_t)(w16 >> 1);                // linear attack
			case 2:  return 32767 - (int32_t)(w16 >> 1);        // linear decay
			default:
			{
				const uint32_t i = w16 >> 8;                    // gaussian
				const int32_t  f = (int32_t)(w16 & 255u);
				const int32_t  g0 = gaussTab[i], g1 = gaussTab[i + 1];
				return g0 + (((g1 - g0) * f) >> 8);
			}
		}
	}

	// ---- render one oscillator sample (-2048..2047) ------------------------------
	inline int32_t Render(Pulsar& e, uint32_t incF, uint32_t incP,
	                      int32_t seg, int32_t frac, uint32_t win,
	                      uint32_t maskN, uint32_t maskM)
	{
		e.trig = false;
		const uint32_t prevF = e.phF;
		e.phF += incF;

		if (e.phF < prevF)
		{
			// fundamental period elapsed: restart pulsaret (hard-sync style)
			e.trig = true;
			e.phP  = 0;
			bool masked = false;
			if (maskN > 0)
			{
				if (e.maskAcc >= maskN) e.maskAcc = 0;       // group size changed
				e.maskAcc += (uint16_t)maskM;
				if (e.maskAcc >= maskN) { e.maskAcc -= (uint16_t)maskN; masked = true; }
			}
			e.masked = masked;
			e.active = !masked;
		}
		else if (e.active)
		{
			const uint32_t prevP = e.phP;
			e.phP += incP;
			if (e.phP < prevP) e.active = false;             // pulsaret finished -> silence
		}

		if (!e.active) return 0;

		const uint32_t p = e.phP;
		int32_t a, b;
		if (seg == 0) { a = Sine(p); b = Tri(p); }
		else          { a = Tri(p);  b = Saw(p); }
		int32_t s = (a * (4096 - frac) + b * frac) >> 12;    // morph crossfade, Q15

		s = (s * Window(win, p)) >> 15;                      // apply window
		s >>= 4;                                             // Q15 -> 12 bit
		if (s > 2047) s = 2047;
		if (s < -2048) s = -2048;
		return s;
	}
};

int main()
{
	static PulsarVCO card;
	card.Run();
	return 0;
}
