require_extension(EXT_ZFBFMIN);
require_fp;
softfloat_roundingMode = RM;
WRITE_FRD(f32_to_bf16(f32(FRS1)));
set_fp_exceptions;
