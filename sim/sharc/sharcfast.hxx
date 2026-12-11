// Predecoded instructions (podxt; not part of MAME's interpreter).
//
// The firmware runs the same few hundred instructions every audio frame, so each program memory word keeps a handler
// that already knows the instruction's form: which memory access, which direction, which compute operation. That
// takes the opcode decoding, and the hard-to-predict branches that come with it, out of the run loop. The handlers
// are the sharcop_* handlers of sharcops.hxx with those choices made at compile time; any form without one decodes
// to the sharcop_* handler itself, so results are the same either way.

// Compute operations with an inline form (see compute_fast). CK_OTHER is anything else: COMPUTE's switch.
enum : int { CK_NONE, CK_FMUL_FADD, CK_FMUL_FSUB, CK_FMUL, CK_FADD, CK_FSUB, CK_OTHER, CK_COUNT };

static constexpr int compute_kind(uint32_t compute)
{
	if (!compute)
		return CK_NONE;
	if ((compute & 0x7e0000) == 0x580000)
		return (compute & 0x10000) ? CK_FMUL_FSUB : CK_FMUL_FADD;
	switch (compute & 0x7ff000)
	{
		case 0x081000: return CK_FADD;
		case 0x082000: return CK_FSUB;
		case 0x130000: return CK_FMUL;
		default: return CK_OTHER;
	}
}

template <int K>
ATTR_FORCE_INLINE void adsp21062_device::compute_k(uint32_t opcode)
{
	if (K == CK_FMUL_FADD || K == CK_FMUL_FSUB)
	{
		int const fm = (opcode >> 12) & 0xf;
		int const fa = (opcode >> 8) & 0xf;
		int const fxm = (opcode >> 6) & 0x3;
		int const fym = ((opcode >> 4) & 0x3) + 4;
		int const fxa = ((opcode >> 2) & 0x3) + 8;
		int const fya = (opcode & 0x3) + 12;
		if (K == CK_FMUL_FSUB)
			compute_fmul_fsub(fm, fxm, fym, fa, fxa, fya);
		else
			compute_fmul_fadd(fm, fxm, fym, fa, fxa, fya);
	}
	else if (K == CK_FADD)
		compute_fadd((opcode >> 8) & 0xf, (opcode >> 4) & 0xf, opcode & 0xf);
	else if (K == CK_FSUB)
		compute_fsub((opcode >> 8) & 0xf, (opcode >> 4) & 0xf, opcode & 0xf);
	else if (K == CK_FMUL)
		compute_fmul((opcode >> 8) & 0xf, (opcode >> 4) & 0xf, opcode & 0xf);
	else if (K == CK_OTHER)
		COMPUTE(opcode);
}

template <auto F>
void adsp21062_device::fop_call(adsp21062_device *d, pm_cell *cell)
{
	(d->*F)(cell->word);
}

// What every program memory word starts as, and goes back to when it is written. (The cell comes as an argument
// because the core's pc is not always the instruction's address: at a loop end it is already the loop's top.)
void adsp21062_device::fop_decode(adsp21062_device *d, pm_cell *cell)
{
	bool simple = false;
	cell->fn = d->decode_fast(cell->word, simple);
	if (simple)
		cell->word |= PM_SIMPLE;
	cell->fn(d, cell);
}

/* compute (sharcop_compute) */
template <int K, bool T>
ATTR_FORCE_INLINE void adsp21062_device::fop_compute(uint64_t op)
{
	if (T || IF_CONDITION_CODE_slow(op_get_cond(op)))
		compute_k<K>(op_get_compute(op));
}

/* compute / dreg <-> DM / dreg <-> PM (sharcop_compute_dreg_dm_dreg_pm) */
template <int K, bool DMD, bool PMD>
ATTR_FORCE_INLINE void adsp21062_device::fop_dm_pm(uint64_t op)
{
	int const pm_dreg = (op >> 23) & 0xf;
	int const pmm = op_get_pmm(op);
	int const pmi = op_get_pmi(op);
	int const dm_dreg = (op >> 33) & 0xf;
	int const dmm = op_get_dmm(op);
	int const dmi = op_get_dmi(op);

	uint32_t const parallel_pm_dreg = REG(pm_dreg);
	uint32_t const parallel_dm_dreg = REG(dm_dreg);

	compute_k<K>(op_get_compute(op));

	if (PMD)        // dreg -> PM
		pm_write32(PM_REG_I(pmi), parallel_pm_dreg);
	else            // PM -> dreg
		REG(pm_dreg) = pm_read32(PM_REG_I(pmi));
	PM_REG_I(pmi) += PM_REG_M(pmm);
	UPDATE_CIRCULAR_BUFFER_PM(pmi);

	if (DMD)        // dreg -> DM
		dm_write32(DM_REG_I(dmi), parallel_dm_dreg);
	else            // DM -> dreg
		REG(dm_dreg) = dm_read32(DM_REG_I(dmi));
	DM_REG_I(dmi) += DM_REG_M(dmm);
	UPDATE_CIRCULAR_BUFFER_DM(dmi);
}

/* compute / ureg <-> DM|PM, pre- or post-modify, always executed (sharcop_compute_ureg_dmpm_premod / _postmod) */
template <int K, bool POST, bool G, bool D, bool DREG>
ATTR_FORCE_INLINE void adsp21062_device::fop_ureg_dmpm(uint64_t op)
{
	int const i = (op >> 41) & 0x7;
	int const m = (op >> 38) & 0x7;
	int const ureg = (op >> 23) & 0xff;

	uint32_t const parallel_ureg = DREG ? uint32_t(REG(ureg)) : GET_UREG(ureg);

	compute_k<K>(op_get_compute(op));

	if (G)      /* PM */
	{
		uint32_t const a = POST ? PM_REG_I(i) : PM_REG_I(i) + PM_REG_M(m);
		if (D)      /* ureg -> PM */
		{
			if (!DREG && ureg == 0xdb)       /* PX register access is always 48-bit */
				pm_write48(a, m_core->px);
			else
				pm_write32(a, parallel_ureg);
		}
		else        /* PM <- ureg */
		{
			if (DREG)
				REG(ureg) = pm_read32(a);
			else if (ureg == 0xdb)       /* PX register access is always 48-bit */
				m_core->px = pm_read48(a);
			else
				SET_UREG(ureg, pm_read32(a));
		}
		if (POST)
		{
			PM_REG_I(i) += PM_REG_M(m);
			UPDATE_CIRCULAR_BUFFER_PM(i);
		}
	}
	else        /* DM */
	{
		uint32_t const a = POST ? DM_REG_I(i) : DM_REG_I(i) + DM_REG_M(m);
		if (D)      /* ureg -> DM */
			dm_write32(a, parallel_ureg);
		else if (DREG)
			REG(ureg) = dm_read32(a);
		else        /* DM <- ureg */
			SET_UREG(ureg, dm_read32(a));
		if (POST)
		{
			DM_REG_I(i) += DM_REG_M(m);
			UPDATE_CIRCULAR_BUFFER_DM(i);
		}
	}
}

/* compute / dreg <-> DM|PM, immediate modify, always executed (sharcop_compute_*_immmod) */
template <int K, bool PM, bool WR, bool U>
ATTR_FORCE_INLINE void adsp21062_device::fop_immmod(uint64_t op)
{
	int const dreg = (op >> 23) & 0xf;
	int const i = (op >> 41) & 0x7;
	int const mod = op_get_reladdr(op);

	uint32_t const parallel_dreg = REG(dreg);

	compute_k<K>(op_get_compute(op));

	uint32_t &index = PM ? PM_REG_I(i) : DM_REG_I(i);
	uint32_t const a = U ? index : index + mod;
	if (WR)
	{
		if (PM)
			pm_write32(a, parallel_dreg);
		else
			dm_write32(a, parallel_dreg);
	}
	else
		REG(dreg) = PM ? pm_read32(a) : dm_read32(a);
	if (U)      /* post-modify with update */
	{
		index += mod;
		if (PM)
			UPDATE_CIRCULAR_BUFFER_PM(i)
		else
			UPDATE_CIRCULAR_BUFFER_DM(i)
	}
}

/* compute / ureg <-> ureg, always executed (sharcop_compute_ureg_to_ureg) */
template <int K, bool SD, bool DD>
ATTR_FORCE_INLINE void adsp21062_device::fop_ureg2ureg(uint64_t op)
{
	int const src_ureg = op_get_ureg_src(op);
	int const dst_ureg = op_get_ureg_dst(op);

	uint32_t const parallel_ureg = SD ? uint32_t(REG(src_ureg)) : GET_UREG(src_ureg);

	compute_k<K>(op_get_compute(op));

	if (DD)
		REG(dst_ureg) = int32_t(parallel_ureg);
	else
		SET_UREG(dst_ureg, parallel_ureg);
}


// ---------------------------------------------------------------------------------------------
// Leaf handlers: the instructions the amp models are made of (the float multiply/add compute forms, data registers,
// internal RAM), written so the usual case is one straight piece of code with no calls. They check first and change
// the core only once nothing can go wrong: a NaN, infinity or denormal, an address outside internal RAM or a watched
// one hands the untouched instruction to its sharcop_* handler, which is what defines the result.

// the instruction's sharcop_* handler, as a tail call
#define LOP_BAIL() return d->m_sharc_fast[(op >> 39) & 0x1ff](d, cell)

// Normal words of internal RAM: block 0 (0x8000-0x9FFF) or block 1 (0xC000-0xDFFF)
static constexpr bool ram_addr(uint32_t a) { return ((a - 0x8000) & ~0x4000u) < 0x2000; }

ATTR_FORCE_INLINE uint32_t adsp21062_device::ram_read(uint32_t a) const
{
	const uint32_t o = a - 0x8000;
	if (o & 0x4000)
	{
		const uint16_t *const p = &blk[1][(o & 0x1fff) * 2];
		return p[0] | (uint32_t(p[1]) << 16);
	}
	return uint32_t(pmem[o].word >> 16);
}

ATTR_FORCE_INLINE void adsp21062_device::ram_write(uint32_t a, uint32_t v)
{
	const uint32_t o = a - 0x8000;
	if (o & 0x4000)
	{
		uint16_t *const p = &blk[1][(o & 0x1fff) * 2];
		p[0] = uint16_t(v);
		p[1] = uint16_t(v >> 16);
	}
	else
	{
		pmem[o].word = (pmem[o].word & 0xffff) | (uint64_t(v) << 16);
		pmem[o].fn = &adsp21062_device::fop_decode;
	}
}

// I += modifier, wrapped into the circular buffer [B, B+L) when L is set (UPDATE_CIRCULAR_BUFFER_*)
template <class DAG>
ATTR_FORCE_INLINE void adsp21062_device::post_modify(DAG &dag, int i, uint32_t mod)
{
	uint32_t v = dag.i[i] + mod;
	if (const uint32_t l = dag.l[i]; l != 0)
	{
		const uint32_t b = dag.b[i];
		if (v >= b + l)
			v -= l;
		else if (v < b)
			v += l;
	}
	dag.i[i] = v;
}

// Fx * Fy when the product is a normal number or zero: only MN to report (see fmul_bits). False otherwise.
ATTR_FORCE_INLINE bool adsp21062_device::fmul_plain(uint32_t x, uint32_t y, uint32_t &r, uint32_t &a)
{
	r = std::bit_cast<uint32_t>(std::bit_cast<float>(x) * std::bit_cast<float>(y));
	if (const uint32_t v = (r << 1) - 0x01000000u; v >= 0xfe000000u && v != 0xff000000u) [[unlikely]]
		return false;	// infinity, NaN (also from a NaN or infinite operand) or denormal
	a |= (r >> 25) & MN;
	return true;
}

// Fx + Fy or Fx - Fy when the operands and the result are normal numbers or zeros: AN, AZ and AF to report, nothing
// to flush (see faddsub_bits). False otherwise.
template <bool Sub>
ATTR_FORCE_INLINE bool adsp21062_device::faddsub_plain(uint32_t x, uint32_t y, uint32_t &r, uint32_t &a)
{
	if (const uint32_t v = (x << 1) - 0x01000000u; v >= 0xfe000000u && v != 0xff000000u) [[unlikely]]
		return false;
	if (const uint32_t v = (y << 1) - 0x01000000u; v >= 0xfe000000u && v != 0xff000000u) [[unlikely]]
		return false;
	const float fx = std::bit_cast<float>(x), fy = std::bit_cast<float>(y);
	r = std::bit_cast<uint32_t>(Sub ? fx - fy : fx + fy);
	if (const uint32_t v = (r << 1) - 0x01000000u; v >= 0xfe000000u) [[unlikely]]
	{
		if (v != 0xff000000u)
			return false;
		a |= AZ;
	}
	a |= ((r >> 29) & AN) | AF;
	return true;
}

// The compute operation of kind K (not CK_OTHER), done only if it is plain: false means the core is untouched
template <int K>
ATTR_FORCE_INLINE bool adsp21062_device::compute_plain(sharc_internal_state &c, uint32_t opcode)
{
	if (K == CK_FMUL_FADD || K == CK_FMUL_FSUB)
	{
		int const fm = (opcode >> 12) & 0xf;
		int const fa = (opcode >> 8) & 0xf;
		int const fxm = (opcode >> 6) & 0x3;
		int const fym = ((opcode >> 4) & 0x3) + 4;
		int const fxa = ((opcode >> 2) & 0x3) + 8;
		int const fya = (opcode & 0x3) + 12;
		uint32_t a = 0, r_mul, r_alu;
		if (!fmul_plain(uint32_t(c.r[fxm].r), uint32_t(c.r[fym].r), r_mul, a))
			return false;
		if (!faddsub_plain<K == CK_FMUL_FSUB>(uint32_t(c.r[fxa].r), uint32_t(c.r[fya].r), r_alu, a))
			return false;
		c.astat = (c.astat & ~(MN | MV | MU | MI | AZ | AN | AV | AC | AS | AI)) | a;
		c.r[fm].r = int32_t(r_mul);
		c.r[fa].r = int32_t(r_alu);
	}
	else if (K == CK_FADD || K == CK_FSUB)
	{
		uint32_t a = 0, r;
		if (!faddsub_plain<K == CK_FSUB>(uint32_t(c.r[(opcode >> 4) & 0xf].r), uint32_t(c.r[opcode & 0xf].r), r, a))
			return false;
		c.astat = (c.astat & ~(AZ | AN | AV | AC | AS | AI)) | a;
		c.r[(opcode >> 8) & 0xf].r = int32_t(r);
	}
	else if (K == CK_FMUL)
	{
		uint32_t a = 0, r;
		if (!fmul_plain(uint32_t(c.r[(opcode >> 4) & 0xf].r), uint32_t(c.r[opcode & 0xf].r), r, a))
			return false;
		c.astat = (c.astat & ~(MN | MV | MU | MI)) | a;
		c.r[(opcode >> 8) & 0xf].r = int32_t(r);
	}
	return true;
}

/* compute, always executed (sharcop_compute) */
template <int K>
void adsp21062_device::lop_compute(adsp21062_device *d, pm_cell *cell)
{
	const uint64_t op = cell->word;
	if (!compute_plain<K>(*d->m_core, op_get_compute(op)))
		LOP_BAIL();
}

/* compute / dreg <-> DM / dreg <-> PM (sharcop_compute_dreg_dm_dreg_pm) */
template <int K, bool DMD, bool PMD>
void adsp21062_device::lop_dm_pm(adsp21062_device *d, pm_cell *cell)
{
	sharc_internal_state &c = *d->m_core;
	const uint64_t op = cell->word;
	int const pm_dreg = (op >> 23) & 0xf;
	int const pmm = op_get_pmm(op);
	int const pmi = op_get_pmi(op);
	int const dm_dreg = (op >> 33) & 0xf;
	int const dmm = op_get_dmm(op);
	int const dmi = op_get_dmi(op);

	const uint32_t pa = c.dag2.i[pmi], da = c.dag1.i[dmi];
	if (!ram_addr(pa) || !ram_addr(da) || (PMD && pa < d->watch_hi && pa >= d->watch_lo) || (DMD && da < d->watch_hi && da >= d->watch_lo)) [[unlikely]]
		LOP_BAIL();
	uint32_t const parallel_pm_dreg = uint32_t(c.r[pm_dreg].r);
	uint32_t const parallel_dm_dreg = uint32_t(c.r[dm_dreg].r);
	if (!compute_plain<K>(c, op_get_compute(op))) [[unlikely]]
		LOP_BAIL();

	if (PMD)        // dreg -> PM
		d->ram_write(pa, parallel_pm_dreg);
	else            // PM -> dreg
		c.r[pm_dreg].r = int32_t(d->ram_read(pa));
	post_modify(c.dag2, pmi, c.dag2.m[pmm]);

	if (DMD)        // dreg -> DM
		d->ram_write(da, parallel_dm_dreg);
	else            // DM -> dreg
		c.r[dm_dreg].r = int32_t(d->ram_read(da));
	post_modify(c.dag1, dmi, c.dag1.m[dmm]);
}

/* compute / dreg <-> DM|PM, pre- or post-modify, always executed (sharcop_compute_ureg_dmpm_premod / _postmod) */
template <int K, bool POST, bool G, bool D>
void adsp21062_device::lop_dreg_dmpm(adsp21062_device *d, pm_cell *cell)
{
	sharc_internal_state &c = *d->m_core;
	const uint64_t op = cell->word;
	int const i = (op >> 41) & 0x7;
	int const m = (op >> 38) & 0x7;
	int const dreg = (op >> 23) & 0xf;

	sharc_internal_state::SHARC_DAG &dag = G ? c.dag2 : c.dag1;
	const uint32_t mod = dag.m[m];
	const uint32_t a = POST ? dag.i[i] : dag.i[i] + mod;
	if (!ram_addr(a) || (D && a < d->watch_hi && a >= d->watch_lo)) [[unlikely]]
		LOP_BAIL();
	uint32_t const parallel_dreg = uint32_t(c.r[dreg].r);
	if (!compute_plain<K>(c, op_get_compute(op))) [[unlikely]]
		LOP_BAIL();

	if (D)
		d->ram_write(a, parallel_dreg);
	else
		c.r[dreg].r = int32_t(d->ram_read(a));
	if (POST)
		post_modify(dag, i, mod);
}

/* compute / dreg <-> DM|PM, immediate modify, always executed (sharcop_compute_*_immmod) */
template <int K, bool PM, bool WR, bool U>
void adsp21062_device::lop_immmod(adsp21062_device *d, pm_cell *cell)
{
	sharc_internal_state &c = *d->m_core;
	const uint64_t op = cell->word;
	int const dreg = (op >> 23) & 0xf;
	int const i = (op >> 41) & 0x7;
	uint32_t const mod = uint32_t(op_get_reladdr(op));

	sharc_internal_state::SHARC_DAG &dag = PM ? c.dag2 : c.dag1;
	const uint32_t a = U ? dag.i[i] : dag.i[i] + mod;
	if (!ram_addr(a) || (WR && a < d->watch_hi && a >= d->watch_lo)) [[unlikely]]
		LOP_BAIL();
	uint32_t const parallel_dreg = uint32_t(c.r[dreg].r);
	if (!compute_plain<K>(c, op_get_compute(op))) [[unlikely]]
		LOP_BAIL();

	if (WR)
		d->ram_write(a, parallel_dreg);
	else
		c.r[dreg].r = int32_t(d->ram_read(a));
	if (U)      /* post-modify with update */
		post_modify(dag, i, mod);
}

/* compute / dreg -> dreg, always executed (sharcop_compute_ureg_to_ureg) */
template <int K>
void adsp21062_device::lop_dreg2dreg(adsp21062_device *d, pm_cell *cell)
{
	sharc_internal_state &c = *d->m_core;
	const uint64_t op = cell->word;
	uint32_t const parallel_dreg = uint32_t(c.r[op_get_ureg_src(op)].r);
	if (!compute_plain<K>(c, op_get_compute(op))) [[unlikely]]
		LOP_BAIL();
	c.r[op_get_ureg_dst(op)].r = int32_t(parallel_dreg);
}

#undef LOP_BAIL

#define FOP(...) &adsp21062_device::fop_call<&adsp21062_device::__VA_ARGS__>
#define LOP(...) &adsp21062_device::__VA_ARGS__
#define LOP_BB(f, ...) { { LOP(f<__VA_ARGS__, false, false>), LOP(f<__VA_ARGS__, false, true>) }, { LOP(f<__VA_ARGS__, true, false>), LOP(f<__VA_ARGS__, true, true>) } }
#define LOP_EACH_K(X) { X(CK_NONE), X(CK_FMUL_FADD), X(CK_FMUL_FSUB), X(CK_FMUL), X(CK_FADD), X(CK_FSUB) }
#define FOP_BB(f, ...) { { FOP(f<__VA_ARGS__, false, false>), FOP(f<__VA_ARGS__, false, true>) }, { FOP(f<__VA_ARGS__, true, false>), FOP(f<__VA_ARGS__, true, true>) } }
#define FOP_EACH_K(X) { X(CK_NONE), X(CK_FMUL_FADD), X(CK_FMUL_FSUB), X(CK_FMUL), X(CK_FADD), X(CK_FSUB), X(CK_OTHER) }

// A register an instruction can load without consequences beyond the register itself: R, I, M, L, B (0x00-0x4F).
// The rest are the program sequencer's and the system registers: IMASK, MODE1, PCSTKP ...
static constexpr bool plain_ureg(unsigned ureg) { return ureg < 0x50; }

// The handler for an instruction. _simple: it only computes and moves data. It cannot branch, touch the loop or PC
// stacks, the interrupt state or MODE1, or stop the core, so run() can execute it without its per-instruction checks.
adsp21062_device::fast_op adsp21062_device::decode_fast(uint64_t op, bool &_simple) const
{
	const unsigned top = unsigned(op >> 32) & 0xff80;	// as the opcode table has it: the top 9 bits of the instruction
	const int k = compute_kind(op_get_compute(op));
	const bool always = op_get_cond(op) == 0x1f;
	const fast_op old = m_sharc_fast[(op >> 39) & 0x1ff];

	if ((top & 0xe000) == 0x2000)	// compute, dreg <-> DM, dreg <-> PM
	{
#define X(k) FOP_BB(fop_dm_pm, k)
		static const fast_op t[CK_COUNT][2][2] = FOP_EACH_K(X);
#undef X
#define X(k) LOP_BB(lop_dm_pm, k)
		static const fast_op leaf[CK_OTHER][2][2] = LOP_EACH_K(X);
#undef X
		_simple = true;
		return k != CK_OTHER ? leaf[k][(op >> 44) & 1][(op >> 37) & 1] : t[k][(op >> 44) & 1][(op >> 37) & 1];
	}
	if ((top & 0xff00) == 0x0100)	// compute
	{
#define X(k) { FOP(fop_compute<k, false>), FOP(fop_compute<k, true>) }
		static const fast_op t[CK_COUNT][2] = FOP_EACH_K(X);
#undef X
#define X(k) LOP(lop_compute<k>)
		static const fast_op leaf[CK_OTHER] = LOP_EACH_K(X);
#undef X
		_simple = true;
		return always && k != CK_OTHER ? leaf[k] : t[k][always];
	}
	if ((top & 0xe000) == 0x4000)	// compute, ureg <-> DM|PM, register modify
	{
#define X(k) { { FOP_BB(fop_ureg_dmpm, k, false, false), FOP_BB(fop_ureg_dmpm, k, false, true) }, { FOP_BB(fop_ureg_dmpm, k, true, false), FOP_BB(fop_ureg_dmpm, k, true, true) } }
		static const fast_op t[CK_COUNT][2][2][2][2] = FOP_EACH_K(X);
#undef X
		const unsigned ureg = (op >> 23) & 0xff;
		const bool store = (op >> 31) & 1;
#define X(k) { LOP_BB(lop_dreg_dmpm, k, false), LOP_BB(lop_dreg_dmpm, k, true) }
		static const fast_op leaf[CK_OTHER][2][2][2] = LOP_EACH_K(X);
#undef X
		_simple = store || plain_ureg(ureg);
		if (!always)
			return old;
		if (k != CK_OTHER && ureg < 0x10)
			return leaf[k][(top >> 12) & 1][(op >> 32) & 1][store];
		return t[k][(top >> 12) & 1][(op >> 32) & 1][store][ureg < 0x10];
	}
	if ((top & 0xf000) == 0x6000)	// compute, dreg <-> DM|PM, immediate modify
	{
#define X(k) { FOP_BB(fop_immmod, k, false), FOP_BB(fop_immmod, k, true) }
		static const fast_op t[CK_COUNT][2][2][2] = FOP_EACH_K(X);
#undef X
#define X(k) { LOP_BB(lop_immmod, k, false), LOP_BB(lop_immmod, k, true) }
		static const fast_op leaf[CK_OTHER][2][2][2] = LOP_EACH_K(X);
#undef X
		_simple = true;
		if (!always)
			return old;
		return k != CK_OTHER ? leaf[k][(top >> 8) & 1][(top >> 7) & 1][(op >> 38) & 1] : t[k][(top >> 8) & 1][(top >> 7) & 1][(op >> 38) & 1];
	}
	if ((top & 0xf000) == 0x7000)	// compute, ureg -> ureg
	{
#define X(k) FOP_BB(fop_ureg2ureg, k)
		static const fast_op t[CK_COUNT][2][2] = FOP_EACH_K(X);
#undef X
#define X(k) LOP(lop_dreg2dreg<k>)
		static const fast_op leaf[CK_OTHER] = LOP_EACH_K(X);
#undef X
		const bool sd = op_get_ureg_src(op) < 0x10, dd = op_get_ureg_dst(op) < 0x10;
		_simple = plain_ureg(op_get_ureg_dst(op));
		if (op_get_cond_ureg(op) != 0x1f)
			return old;
		return k != CK_OTHER && sd && dd ? leaf[k] : t[k][sd][dd];
	}

	// the forms without a handler of their own: which of them are simple
	const unsigned ureg = (op >> 32) & 0xff;
	if ((top & 0xf000) == 0x8000 || (top & 0xf000) == 0x9000)	// immediate shift with dreg <-> DM|PM, immediate data -> DM|PM
		_simple = true;
	else if ((top & 0xe100) == 0xa000)	// ureg <- DM|PM, indirect
		_simple = plain_ureg(ureg);
	else if ((top & 0xe100) == 0xa100)	// ureg -> DM|PM, indirect
		_simple = true;
	else
		switch (top & 0xff00)
		{
			case 0x0000: _simple = (top & 0x80) == 0; break;	// NOP (not IDLE)
			case 0x0200: case 0x0400: _simple = true; break;	// immediate shift; compute and modify
			case 0x0f00: case 0x1000: case 0x1200: _simple = plain_ureg(ureg); break;	// ureg <- immediate, DM, PM
			case 0x1100: case 0x1300: _simple = true; break;	// ureg -> DM, PM
			case 0x1600: _simple = (top & 0x80) == 0; break;	// modify (not bit reverse)
			default: break;	// jumps, calls, returns, loops, stacks, system register bits
		}
	return old;
}

#undef FOP
#undef LOP
#undef LOP_BB
#undef LOP_EACH_K
#undef FOP_BB
#undef FOP_EACH_K
