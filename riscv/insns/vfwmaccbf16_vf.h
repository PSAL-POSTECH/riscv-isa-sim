// vfwmaccbf16.vf vd, rs1, vs2, vm: vd = rs1 * vs2 + vd, rounded once (Zvfbfwma)
VI_VFP_BF16_VF_LOOP_WIDE
({
  vd = f32_mulAdd(rs1, vs2, vd);
})
