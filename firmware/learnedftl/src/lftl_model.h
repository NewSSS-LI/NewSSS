//////////////////////////////////////////////////////////////////////////////////
// lftl_model.h for Cosmos+ OpenSSD
//
// In-place-update linear model + bitmap filter (LearnedFTL paper, Section III-B).
// One model per group (= one GTD entry = one translation page on this board).
// No NAND I/O and no firmware dependency in here.
//
// The model is the paper's parameter array <k, b, off>[N] and a bitmap:
//   - piece n covers the LPN offsets [off[n], off[n + 1]) of the group (the last
//     piece up to LFTL_GROUP_SPAN). A piece whose range is empty is unused;
//   - the predicted VSA of LPN offset x in piece n is
//     ref + round(k[n] * x + b[n]). x counts from the group's first LPN, not from
//     the piece (paper: y = k_n x (LPN - LPNstart) + b_n), so moving a piece
//     boundary does not change the predictions of the LPNs that stay in a piece;
//   - ref is the VSA the predictions count from: the start of the superblock
//     the group's last GC wrote it to (paper: "the offset of PPNs ... from this GTD
//     entry's starting PPN"). The paper keeps it in the GTD entry; here it is a
//     field of the model (4B);
//   - a bitmap bit is set only after the stored parameters reproduce the real VSA
//     of that LPN, so a model hit is always correct.
//
// Number format follows the paper (Section IV-A, "Memory consumption"): k and b
// are 2B float16, off is a 2B integer. Prediction computes in float32 from the
// stored float16 values and rounds to the nearest integer. On this board offsets
// go up to 4095 and float16 represents only even integers above 2048; such
// predictions simply get no bit (measured on the board: 2 percentage points of
// GC-trained LPNs, see the docs).
//
// Not in the paper, and how this code fills the gap:
//   - a piece predicts only into the superblock of ref. The paper's group keeps
//     its data in contiguous blocks, and a write that went to another
//     superblock cannot be predicted from ref anyway;
//   - the size: 4 + 59 * 6 + 512 = 870 bytes (paper: 128 bytes for 512 LPNs).
//////////////////////////////////////////////////////////////////////////////////

#ifndef LFTL_MODEL_H_
#define LFTL_MODEL_H_

#include "lftl_config.h"

typedef struct _LFTL_MODEL {
	unsigned int ref;								// VSA the predictions count from, VSA_NONE if unset
	unsigned short off[LFTL_PIECES_PER_GROUP];		// first LPN offset of each piece, non-decreasing, off[0] = 0
	_Float16 k[LFTL_PIECES_PER_GROUP];
	_Float16 b[LFTL_PIECES_PER_GROUP];
	unsigned int bitmap[LFTL_SLICES_PER_GROUP / 32];
} LFTL_MODEL, *P_LFTL_MODEL;

void LftlModelReset(P_LFTL_MODEL model);

// VSA of LPN offset x if its bit is set, otherwise VSA_NONE.
unsigned int LftlModelLookup(const LFTL_MODEL *model, unsigned int x);

// Must be called before the mapping of offset x changes.
void LftlModelClearBit(P_LFTL_MODEL model, unsigned int x);

// Sequential initialization (Section III-E1) for a write of offset x to vsa.
// runStart is the offset where the contiguous run ending at x began.
void LftlModelOnWrite(P_LFTL_MODEL model, unsigned int x, unsigned int runStart, unsigned int vsa);

// Training via GC (Section III-E2, steps 3 and 4). map[x] is the VSA of offset x
// or VSA_NONE, ref is the start VSA of the superblock GC wrote the group to (VSA_NONE
// if the group is empty). Rebuilds the model and returns how many LPNs are
// predictable.
unsigned int LftlModelTrain(P_LFTL_MODEL model, const unsigned int *map, unsigned int ref);

#endif /* LFTL_MODEL_H_ */
