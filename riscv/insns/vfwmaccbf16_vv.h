// vfwmaccbf16.vv vd, vs1, vs2, vm: vd = vs1 * vs2 + vd, rounded once (Zvfbfwma)
VI_VFP_BF16_VV_LOOP_WIDE
({
  vd = f32_mulAdd(vs1, vs2, vd);
})
