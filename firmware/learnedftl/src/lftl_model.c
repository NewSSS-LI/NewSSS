//////////////////////////////////////////////////////////////////////////////////
// lftl_model.c for Cosmos+ OpenSSD
//////////////////////////////////////////////////////////////////////////////////

#include "lftl_model.h"

#define N				LFTL_PIECES_PER_GROUP
#define BitWord(x)		((x) >> 5)
#define BitMask(x)		(1u << ((x) & 31))

// Greedy fit tolerance: a point fits a linear model if the model's value rounds to it.
// "Error bound 0" in the sense of the bitmap, which accepts only exact
// predictions; the small margin keeps a value of exactly .5 out.
#define FIT_DELTA		0.499f

static unsigned int PieceEnd(const LFTL_MODEL *model, unsigned int n)
{
	return (n + 1 < N) ? model->off[n + 1] : LFTL_GROUP_SPAN;
}

// The piece whose range holds offset x: the last n with off[n] <= x. Pieces with
// an empty range are skipped this way, since the next piece has the same off.
static unsigned int PieceOf(const LFTL_MODEL *model, unsigned int x)
{
	unsigned int lo = 0, hi = N - 1;

	while(lo < hi)
	{
		unsigned int mid = (lo + hi + 1) / 2;

		if(model->off[mid] <= x)
			lo = mid;
		else
			hi = mid - 1;
	}

	return lo;
}

// ref + round(k[n] * x + b[n]) in float32 from the stored float16 values, or
// VSA_NONE when the result leaves the superblock of ref.
static unsigned int PredictWith(const LFTL_MODEL *model, unsigned int n, unsigned int x)
{
	float y = (float)model->k[n] * (float)x + (float)model->b[n];
	int r;

	// Also rejects NaN and infinity, which a float16 overflow produces.
	if((model->ref == VSA_NONE) || !((y > -1.0f) && (y < (float)LFTL_SLICES_PER_LINE)))
		return VSA_NONE;

	r = (int)y;
	if(y - (float)r >= 0.5f)
		r++;
	if(r >= LFTL_SLICES_PER_LINE)
		return VSA_NONE;

	return model->ref + (unsigned int)r;
}

static unsigned int CountBits(const LFTL_MODEL *model, unsigned int from, unsigned int to)
{
	unsigned int x, count = 0;

	for(x = from; x < to; x++)
		if(model->bitmap[BitWord(x)] & BitMask(x))
			count++;

	return count;
}

void LftlModelReset(P_LFTL_MODEL model)
{
	unsigned int i;

	model->ref = VSA_NONE;
	// Until the first GC, pieces split the group evenly, as the authors' repo
	// initializes its models (ssd_init_all_models), so sequential initialization
	// has pieces to replace in every part of the group.
	for(i = 0; i < N; i++)
	{
		model->off[i] = (unsigned short)(i * LFTL_GROUP_SPAN / N);
		model->k[i] = (_Float16)1.0f;
		model->b[i] = (_Float16)0.0f;
	}
	for(i = 0; i < LFTL_SLICES_PER_GROUP / 32; i++)
		model->bitmap[i] = 0;
}

unsigned int LftlModelLookup(const LFTL_MODEL *model, unsigned int x)
{
	if(model->bitmap[BitWord(x)] & BitMask(x))
		return PredictWith(model, PieceOf(model, x), x);

	return VSA_NONE;
}

void LftlModelClearBit(P_LFTL_MODEL model, unsigned int x)
{
	model->bitmap[BitWord(x)] &= ~BitMask(x);
}

// Sequential initialization (Section III-E1). The paper's steps for a run of L
// contiguous LPN-PPN mappings from LPNstart to LPNend:
//   1. clear the bits of the written LPNs (done by the caller, LftlModelClearBit);
//   2. build y = x over the run;
//   3. locate the piece by LPNstart and LPNend and count its valid LPNs, Lold,
//      in the bitmap;
//   4. if Lold < L, replace the piece's linear model in place; a next piece whose range
//      now overlaps gets its off increased until there is no overlap (Fig. 10),
//      and the bitmap is updated from the new model.
// This firmware calls it on every page write, so the run grows one LPN at a time.
// Not in the paper, and how this code fills the gap:
//   - a run over several pieces: the piece that holds LPNstart is replaced;
//   - LPNs of the replaced piece outside the run: the new model does not predict
//     them, so their bits are cleared (the paper accepts the loss by replacing
//     only when Lold < L);
//   - a piece whose whole range the run covers: its range becomes empty and it
//     stays unused until the next GC (N is fixed, so it cannot be removed);
//   - the run is tracked per group across NVMe requests, not per request, and
//     runs shorter than LFTL_SEQ_MIN_RUN are ignored;
//   - if float16 cannot hold the new b exactly, the old model is kept.
void LftlModelOnWrite(P_LFTL_MODEL model, unsigned int x, unsigned int runStart, unsigned int vsa)
{
	unsigned int p = PieceOf(model, x);
	unsigned int runLen = x - runStart + 1;
	unsigned int start, end, oldValid, i;
	_Float16 oldK, oldB;

	// A group that never trained counts from the superblock it is writing into.
	if(model->ref == VSA_NONE)
		model->ref = vsa - vsa % LFTL_SLICES_PER_LINE;

	// The current model of the piece already predicts this write.
	if(PredictWith(model, p, x) == vsa)
	{
		model->bitmap[BitWord(x)] |= BitMask(x);
		return;
	}

	if(runLen < LFTL_SEQ_MIN_RUN)
		return;

	// Step 3: the piece that holds LPNstart.
	p = PieceOf(model, runStart);
	start = model->off[p];
	end = PieceEnd(model, p);

	// The run continues past the end of a piece whose model already describes it:
	// only the boundary moves (no new model, nothing to compare).
	if(PredictWith(model, p, x) != vsa)
	{
		// Step 4: replace only if the run serves more LPNs than the piece now does.
		// The run's own LPNs already have bits only where the piece predicts them.
		oldValid = CountBits(model, start, end);
		if(runLen <= oldValid)
			return;

		// y = x + b through this write. If float16 cannot hold b exactly, the new
		// model would predict nothing, so the old one is kept.
		oldK = model->k[p];
		oldB = model->b[p];
		model->k[p] = (_Float16)1.0f;
		model->b[p] = (_Float16)((float)(int)(vsa - model->ref) - (float)x);
		if(PredictWith(model, p, x) != vsa)
		{
			model->k[p] = oldK;
			model->b[p] = oldB;
			return;
		}

		// The new model serves the run only: the rest of the piece loses its bits.
		for(i = start; i < end; i++)
			LftlModelClearBit(model, i);
	}

	// Fig. 10: following pieces that overlap the run start right after it.
	for(i = p + 1; (i < N) && (model->off[i] <= x); i++)
		model->off[i] = (unsigned short)(x + 1);

	for(i = runStart; i <= x; i++)
		if(PredictWith(model, p, i) == vsa - (x - i))
			model->bitmap[BitWord(i)] |= BitMask(i);
}

// Greedy linear regression (Section III-E2, step 3) over the group's valid
// mappings in LPN order: a segment starts at a point and takes the following
// points as long as one linear function through the first point passes within
// FIT_DELTA of all of them (the feasible slopes form a cone that shrinks with
// every point); the first point that does not fit starts the next segment.
// Not in the paper, and how this code fills the gap:
//   - the error bound: FIT_DELTA, i.e. the rounded prediction is exact (the
//     paper gives no value, and the bitmap accepts only exact predictions);
//   - more segments than N: the N segments with the most points are kept; the points of
//     the others fall into the range of the kept piece before them (the first
//     kept piece starts at offset 0) and get a bit only if that piece's model happens to
//     predict them. The authors' repo does no greedy fit: it splits the sorted
//     valid LPNs into 8 parts of equal count and fits each by least squares
//     (model_training);
//   - fewer segments than N: the remaining pieces get an empty range at the end of
//     the group;
//   - the slope is the middle of the cone, stored as float16, and b is computed
//     from the stored slope. Rounding k and b to float16 can still move a
//     prediction; step 4 then gives that LPN no bit.

static unsigned short segStart[LFTL_SLICES_PER_GROUP];
static unsigned short segCount[LFTL_SLICES_PER_GROUP];
static _Float16 segK[LFTL_SLICES_PER_GROUP];
static _Float16 segB[LFTL_SLICES_PER_GROUP];
static unsigned char segKeep[LFTL_SLICES_PER_GROUP];

static void CloseSegment(unsigned int s, unsigned int x0, float y0, float lo, float hi, unsigned int count)
{
	float k = (count == 1) ? 1.0f : (lo + hi) * 0.5f;
	_Float16 k16 = (_Float16)k;

	segStart[s] = (unsigned short)x0;
	segCount[s] = (unsigned short)count;
	segK[s] = k16;
	segB[s] = (_Float16)(y0 - (float)k16 * (float)x0);
}

unsigned int LftlModelTrain(P_LFTL_MODEL model, const unsigned int *map, unsigned int ref)
{
	unsigned int x, s, n, segs = 0, kept, predictable = 0;
	unsigned int x0 = 0, count = 0;
	float y0 = 0, lo = 0, hi = 0;

	LftlModelReset(model);
	if(ref == VSA_NONE)
		return 0;
	model->ref = ref;

	// Steps 1 and 3: map is indexed by LPN, so the points are already sorted.
	for(x = 0; x < LFTL_GROUP_SPAN; x++)
	{
		float y, dx, a, c;

		if(map[x] == VSA_NONE)
			continue;
		y = (float)(int)(map[x] - ref);

		if(count != 0)
		{
			dx = (float)(x - x0);
			a = (y - FIT_DELTA - y0) / dx;
			c = (y + FIT_DELTA - y0) / dx;
			if(count == 1)
			{
				lo = a;
				hi = c;
				count++;
				continue;
			}
			if((a <= hi) && (c >= lo))
			{
				if(a > lo)
					lo = a;
				if(c < hi)
					hi = c;
				count++;
				continue;
			}
			CloseSegment(segs++, x0, y0, lo, hi, count);
		}
		x0 = x;
		y0 = y;
		count = 1;
	}
	if(count != 0)
		CloseSegment(segs++, x0, y0, lo, hi, count);

	if(segs == 0)
		return 0;

	// Keep the N segments with the most points (all of them if there are fewer).
	for(s = 0; s < segs; s++)
		segKeep[s] = (segs <= N);
	if(segs > N)
		for(kept = 0; kept < N; kept++)
		{
			unsigned int best = segs;

			for(s = 0; s < segs; s++)
				if(!segKeep[s] && ((best == segs) || (segCount[s] > segCount[best])))
					best = s;
			segKeep[best] = 1;
		}

	n = 0;
	for(s = 0; s < segs; s++)
		if(segKeep[s])
		{
			model->off[n] = (n == 0) ? 0 : segStart[s];
			model->k[n] = segK[s];
			model->b[n] = segB[s];
			n++;
		}
	for(; n < N; n++)
	{
		model->off[n] = LFTL_GROUP_SPAN;
		model->k[n] = (_Float16)1.0f;
		model->b[n] = (_Float16)0.0f;
	}

	// Step 4: evaluate with the stored values. Only exact predictions get a bit.
	n = 0;
	for(x = 0; x < LFTL_GROUP_SPAN; x++)
	{
		if(map[x] == VSA_NONE)
			continue;
		while((n + 1 < N) && (model->off[n + 1] <= x))
			n++;
		if(PredictWith(model, n, x) == map[x])
		{
			model->bitmap[BitWord(x)] |= BitMask(x);
			predictable++;
		}
	}

	return predictable;
}
