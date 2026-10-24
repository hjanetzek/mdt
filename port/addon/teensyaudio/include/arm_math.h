//
// arm_math.h
//
// Portable subset of CMSIS-DSP, covering what the Teensy Audio Library
// objects and MicroDexed-touch use. Plain C, the compiler vectorizes the
// loops for NEON. Semantics follow the CMSIS-DSP reference implementation.
//
#ifndef _teensyaudio_arm_math_h
#define _teensyaudio_arm_math_h

#include <stdint.h>
#include <string.h>
#include <math.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int8_t		q7_t;
typedef int16_t		q15_t;
typedef int32_t		q31_t;
typedef int64_t		q63_t;
typedef float		float32_t;
typedef double		float64_t;

typedef enum
{
	ARM_MATH_SUCCESS = 0,
	ARM_MATH_ARGUMENT_ERROR = -1,
	ARM_MATH_LENGTH_ERROR = -2,
	ARM_MATH_SIZE_MISMATCH = -3,
	ARM_MATH_NANINF = -4,
	ARM_MATH_SINGULAR = -5,
	ARM_MATH_TEST_FAILURE = -6
} arm_status;

#ifndef PI
#define PI	3.14159265358979f
#endif

static inline q15_t arm_math_sat_q15_ (int32_t x)
{
	return x > 0x7FFF ? 0x7FFF : (x < -0x8000 ? -0x8000 : (q15_t) x);
}

// CMSIS core intrinsic: saturate to a signed number of bits (1..32)
#define __SSAT(x, bits) arm_math_ssat_ ((int32_t) (x), (bits))
static inline int32_t arm_math_ssat_ (int32_t x, unsigned bits)
{
	int32_t max = (int32_t) ((1u << (bits - 1)) - 1);
	int32_t min = -max - 1;
	return x > max ? max : (x < min ? min : x);
}

// conversions

static inline void arm_q15_to_float (const q15_t *pSrc, float32_t *pDst, uint32_t blockSize)
{
	for (uint32_t i = 0; i < blockSize; i++)
	{
		pDst[i] = (float32_t) pSrc[i] / 32768.0f;
	}
}

static inline void arm_float_to_q15 (const float32_t *pSrc, q15_t *pDst, uint32_t blockSize)
{
	for (uint32_t i = 0; i < blockSize; i++)
	{
		// CMSIS rounds to nearest and saturates
		float32_t f = pSrc[i] * 32768.0f;
		f += f > 0.0f ? 0.5f : -0.5f;
		pDst[i] = arm_math_sat_q15_ ((int32_t) f);
	}
}

// basic math

static inline void arm_copy_q15 (const q15_t *pSrc, q15_t *pDst, uint32_t blockSize)
{
	memmove (pDst, pSrc, blockSize * sizeof (q15_t));
}

static inline void arm_copy_f32 (const float32_t *pSrc, float32_t *pDst, uint32_t blockSize)
{
	memmove (pDst, pSrc, blockSize * sizeof (float32_t));
}

static inline void arm_fill_f32 (float32_t value, float32_t *pDst, uint32_t blockSize)
{
	for (uint32_t i = 0; i < blockSize; i++)
	{
		pDst[i] = value;
	}
}

static inline void arm_fill_q15 (q15_t value, q15_t *pDst, uint32_t blockSize)
{
	for (uint32_t i = 0; i < blockSize; i++)
	{
		pDst[i] = value;
	}
}

static inline void arm_add_q15 (const q15_t *pSrcA, const q15_t *pSrcB, q15_t *pDst, uint32_t blockSize)
{
	for (uint32_t i = 0; i < blockSize; i++)
	{
		pDst[i] = arm_math_sat_q15_ ((int32_t) pSrcA[i] + pSrcB[i]);
	}
}

static inline void arm_add_f32 (const float32_t *pSrcA, const float32_t *pSrcB, float32_t *pDst, uint32_t blockSize)
{
	for (uint32_t i = 0; i < blockSize; i++)
	{
		pDst[i] = pSrcA[i] + pSrcB[i];
	}
}

static inline void arm_mult_f32 (const float32_t *pSrcA, const float32_t *pSrcB, float32_t *pDst, uint32_t blockSize)
{
	for (uint32_t i = 0; i < blockSize; i++)
	{
		pDst[i] = pSrcA[i] * pSrcB[i];
	}
}

static inline void arm_scale_f32 (const float32_t *pSrc, float32_t scale, float32_t *pDst, uint32_t blockSize)
{
	for (uint32_t i = 0; i < blockSize; i++)
	{
		pDst[i] = pSrc[i] * scale;
	}
}

static inline void arm_offset_f32 (const float32_t *pSrc, float32_t offset, float32_t *pDst, uint32_t blockSize)
{
	for (uint32_t i = 0; i < blockSize; i++)
	{
		pDst[i] = pSrc[i] + offset;
	}
}

// shiftBits > 0: left shift with saturation, < 0: arithmetic right shift
static inline void arm_shift_q15 (const q15_t *pSrc, int8_t shiftBits, q15_t *pDst, uint32_t blockSize)
{
	for (uint32_t i = 0; i < blockSize; i++)
	{
		if (shiftBits >= 0)
		{
			pDst[i] = arm_math_sat_q15_ ((int32_t) pSrc[i] << shiftBits);
		}
		else
		{
			pDst[i] = (q15_t) (pSrc[i] >> -shiftBits);
		}
	}
}

// fast math

static inline float32_t arm_sin_f32 (float32_t x)
{
	return sinf (x);
}

// q15/q31: the input range [0, 1) maps to [0, 2 pi)
static inline q15_t arm_sin_q15 (q15_t x)
{
	float y = sinf ((float) x * (float) (2.0 * M_PI / 32768.0));
	return arm_math_sat_q15_ ((int32_t) lrintf (y * 32768.0f));
}

static inline q31_t arm_sin_q31 (q31_t x)
{
	double y = sin ((double) x * (2.0 * M_PI / 2147483648.0)) * 2147483648.0;
	return y >= 2147483647.0 ? 0x7FFFFFFF : (q31_t) lrint (y);
}

static inline float32_t arm_cos_f32 (float32_t x)
{
	return cosf (x);
}

static inline arm_status arm_sqrt_f32 (float32_t in, float32_t *pOut)
{
	if (in >= 0.0f)
	{
		*pOut = sqrtf (in);

		return ARM_MATH_SUCCESS;
	}

	*pOut = 0.0f;

	return ARM_MATH_ARGUMENT_ERROR;
}

// biquad, direct form I, floating point
// coefficients per stage: b0, b1, b2, a1, a2 (a1, a2 already negated as in CMSIS)
// state per stage: x[n-1], x[n-2], y[n-1], y[n-2]

typedef struct
{
	uint32_t numStages;
	float32_t *pState;
	float32_t *pCoeffs;		// not const in Teensy's CMSIS 4 (updated in place)
} arm_biquad_casd_df1_inst_f32;

static inline void arm_biquad_cascade_df1_init_f32 (arm_biquad_casd_df1_inst_f32 *S, uint8_t numStages,
						    const float32_t *pCoeffs, float32_t *pState)
{
	S->numStages = numStages;
	S->pCoeffs = (float32_t *) pCoeffs;
	memset (pState, 0, 4u * numStages * sizeof (float32_t));
	S->pState = pState;
}

static inline void arm_biquad_cascade_df1_f32 (const arm_biquad_casd_df1_inst_f32 *S,
					       const float32_t *pSrc, float32_t *pDst, uint32_t blockSize)
{
	const float32_t *pIn = pSrc;
	const float32_t *pCoeffs = S->pCoeffs;
	float32_t *pState = S->pState;

	for (uint32_t nStage = 0; nStage < S->numStages; nStage++)
	{
		const float32_t b0 = pCoeffs[0], b1 = pCoeffs[1], b2 = pCoeffs[2];
		const float32_t a1 = pCoeffs[3], a2 = pCoeffs[4];
		float32_t Xn1 = pState[0], Xn2 = pState[1], Yn1 = pState[2], Yn2 = pState[3];

		for (uint32_t i = 0; i < blockSize; i++)
		{
			float32_t Xn = pIn[i];
			float32_t Yn = b0 * Xn + b1 * Xn1 + b2 * Xn2 + a1 * Yn1 + a2 * Yn2;
			Xn2 = Xn1;
			Xn1 = Xn;
			Yn2 = Yn1;
			Yn1 = Yn;
			pDst[i] = Yn;
		}

		pState[0] = Xn1;
		pState[1] = Xn2;
		pState[2] = Yn1;
		pState[3] = Yn2;

		pIn = pDst;		// next stage works in place
		pCoeffs += 5;
		pState += 4;
	}
}

#ifdef __cplusplus
}
#endif

#endif
