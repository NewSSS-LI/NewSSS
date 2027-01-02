//////////////////////////////////////////////////////////////////////////////////
// lftl_config.h for Cosmos+ OpenSSD
//
// LearnedFTL (Wang et al., HPCA'24) ported to the Cosmos+ Micron 8C2W board.
//
// Board geometry fixes the whole layout of the design:
//   line (superblock) = the same virtual block on all 16 dies = 4096 slices
//   translation page  = 16KB / 4B = 4096 entries
// so one translation page covers exactly one line's worth of LPNs, and
//   group = 1 GTD entry = 1 translation page = at most one line's worth of LPNs.
// (The paper needs 64 GTD entries per group only because its pages are 4KB.)
//
// The firmware's VSA is already the paper's virtual PPN: die + 16*(block*256 +
// page), i.e. channel, way, page, block from the least significant digit up.
// Therefore VSA == line * 4096 + offset-in-line.
//////////////////////////////////////////////////////////////////////////////////

#ifndef LFTL_CONFIG_H_
#define LFTL_CONFIG_H_

#ifdef LFTL_HOST_TEST
// PC simulator (see test/): geometry can be shrunk with -D to stress GC.
#ifndef USER_BLOCKS_PER_DIE
#define USER_BLOCKS_PER_DIE				2048
#endif
#define USER_DIES						16
#define SLICES_PER_BLOCK				256
#define BYTES_PER_DATA_REGION_OF_PAGE	16384
#define LSA_NONE						0xffffffff
#define VSA_NONE						0xffffffff
#else
#include "address_translation.h"
#endif

//------------------------------------------------------------------
// Experiment knobs
//------------------------------------------------------------------

// 1: LearnedFTL. 0: same firmware without models, i.e. plain TPFTL, the
// baseline the paper builds on.
#ifndef LFTL_ENABLE_MODEL
#define LFTL_ENABLE_MODEL				1
#endif

// Number of cached mappings. Must be a power of two. 32768 entries are 1.56% of
// the 32GB experiment mode's 2,097,152 mappings, near the paper's 1.5%.
#ifndef LFTL_CMT_CAPACITY
#define LFTL_CMT_CAPACITY				32768
#endif

// A group holding this many lines is collected (the paper's group threshold;
// the value is the authors' repo gc_threshold, the paper gives none).
#ifndef LFTL_GC_LINE_THRESHOLD
#define LFTL_GC_LINE_THRESHOLD			5
#endif

// LPNs per group (<= 4096). The difference to the line size is headroom that every
// group keeps inside its line after GC. At 4096 a fully written group's line is
// full right after GC, and uniform random writes degenerate to one whole-group
// copy every few writes (measured WA in the thousands, see the design notes).
// The paper's answer, cross-group allocation, is not implemented in its repo.
// 3776 was picked from full-scale simulation: 3840 gives random write WA 15.6, 3776
// gives 12.8, and 3712 gives 10.8 but sequential rewrite WA 4.5 and almost no spare lines.
#ifndef LFTL_GROUP_SPAN
#define LFTL_GROUP_SPAN					3776
#endif

// GC of the paper (Section III-D): "When there are no empty flash blocks or the
// cumulative number of flash blocks allocated to this GTD entry group reaches a
// threshold, GC is performed on the GTD entry group with the most invalid data
// pages." (The code calls a superblock a "line", as the authors' repo does.)
// When a group needs a new superblock (AllocSlice):
//   1. it holds LFTL_GC_LINE_THRESHOLD superblocks: GC the group with the most
//      invalid pages, whatever the number of free superblocks (the group
//      threshold). Once per allocation: if another group was collected, this
//      group goes on to step 2/3;
//   2. else, below LFTL_GC_FREE_LINE_THRESHOLD free superblocks ("no empty flash
//      blocks"): GC the translation superblocks if they hold
//      LFTL_GC_LINE_THRESHOLD superblocks, else the group with the most invalid
//      pages among the groups that give a superblock back (see
//      SelectVictimGroup);
//   3. else take a free superblock.
// Not in the paper, and how this code fills the gap:
//   - the threshold values: the authors' repo values (free_line_threshold = 3,
//     gc_threshold = 5);
//   - "no empty blocks" is read as fewer than 3 free superblocks, so GC always
//     has a superblock to write to, as the free superblock threshold of
//     GreedyFTL and DFTL;
//   - where translation pages live and how they are collected: the repo's way
//     (trans_wp, batch_gtd_do_gc), see LFTL_TP_MAX_LINES and TpCollect;
//   - what the group does after a threshold GC of another group: it takes a
//     superblock;
//   - under a free superblock shortage, a group with one superblock is not a
//     victim (its GC frees no superblock);
//   - a closed superblock without valid pages is freed at once, without GC
//     (ReclaimIfEmpty).
#ifndef LFTL_GC_FREE_LINE_THRESHOLD
#define LFTL_GC_FREE_LINE_THRESHOLD		3
#endif

// 1: keep the full mapping table as a shadow (LOGICAL_SLICE_MAP on the board,
// which is already allocated) and check every translation against it. A
// mismatch stops the firmware. For bring-up only; turn off when measuring.
#ifndef LFTL_SHADOW_CHECK
#define LFTL_SHADOW_CHECK				0
#endif

//------------------------------------------------------------------
// Layout (derived from the board geometry, not tunable)
//------------------------------------------------------------------

#define LFTL_NUM_LINES					(USER_BLOCKS_PER_DIE)
#define LFTL_SLICES_PER_LINE			((USER_DIES) * (SLICES_PER_BLOCK))
#define LFTL_ENTRIES_PER_TP				((BYTES_PER_DATA_REGION_OF_PAGE) / 4)
#define LFTL_SLICES_PER_GROUP			(LFTL_ENTRIES_PER_TP)	// table size; only LFTL_GROUP_SPAN entries are used
#define LFTL_GROUP_OF(lsa)				((lsa) / LFTL_GROUP_SPAN)
#define LFTL_MAX_GROUPS					(LFTL_NUM_LINES)

// Lines used for a reduced-capacity experiment (EXP_LOGICAL_GB): the same
// lines-per-group ratio as the whole board, 2048 lines for 1999 groups. The
// paper's 6.25% over-provisioning is not enough here: every group needs a line
// of its own because cross-group allocation is not implemented.
#define LFTL_LINES_FOR_GROUPS(g)		(((g) * 2048 + 1998) / 1999)

// The design relies on these; a different board must fail here, not at runtime.
typedef char lftlCheckLineFitsGroup[(LFTL_SLICES_PER_LINE == LFTL_SLICES_PER_GROUP) ? 1 : -1];
typedef char lftlCheckGroupSpan[(LFTL_GROUP_SPAN <= LFTL_SLICES_PER_GROUP) ? 1 : -1];
typedef char lftlCheckCmtPowerOfTwo[((LFTL_CMT_CAPACITY & (LFTL_CMT_CAPACITY - 1)) == 0) ? 1 : -1];

// Translation pages are not given reserved lines. As in the authors' repo (its
// trans_wp), they have their own current line taken from the common free list
// when needed, and their lines go back to it after GC. This bounds the bookkeeping
// array only; GC keeps the count near LFTL_GC_LINE_THRESHOLD.
#define LFTL_TP_MAX_LINES				32

// Pieces per model, N of the paper's <k, b, off>[N]. The same N for every model,
// so a model has a fixed size (the paper: "an in-place update linear model can
// always maintain a fixed space overhead"). Piece boundaries are not fixed: GC
// training sets them (greedy linear regression) and sequential initialization
// moves them.
// The paper uses 8 pieces for a 512-entry translation page ("8 pieces are set by
// default", Section IV-A), 64 LPNs per piece on average, and gives no rule for
// choosing N. Here a model covers LFTL_GROUP_SPAN = 3776 LPNs, so the same ratio
// gives 3776 / 64 = 59 pieces. Without a fixed N, a model could need up to one
// piece per LPN, and all models together would be larger than the full mapping
// table.
#define LFTL_PIECES_PER_GROUP			59

// Sequential initialization: shortest run worth replacing a piece's model for.
#define LFTL_SEQ_MIN_RUN				2

// Upper bound on mappings prefetched from one translation page read.
#define LFTL_PREFETCH_MAX				64

#endif /* LFTL_CONFIG_H_ */
