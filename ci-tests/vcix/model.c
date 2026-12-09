/* A model for the tests: owns all of custom-2, says what it is configured with and what
 * it executes. Built several ways, each with one thing wrong; see run.sh. It leaves the
 * timing face NULL, which Spike does not call. */
#include <stdio.h>
#include <stdlib.h>

#include "coprocessor.h"

#ifndef OPCODE
#define OPCODE 0x5b
#endif
#ifndef ABI
#define ABI CP_ABI_VERSION
#endif

static const cp_encoding encodings[] = {{OPCODE, 0x7f, "everything"}};

static void *create(const cp_params *params, char *error, size_t error_size) {
  static const char *const keys[] = {"vpu_num_lanes", "vpu_spad_base_vaddr", "run_base_path", "not_in_the_file"};
  for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
    const char *value = params->get(params->ctx, keys[i]);
    if (value) printf("[model] %s = <%s>\n", keys[i], value);
    else printf("[model] %s is absent\n", keys[i]);
  }
  fflush(stdout);
  (void)error; (void)error_size;
  return malloc(1);
}

static void destroy(void *self) { free(self); }

static void execute(void *self, const cp_exec_context *context, const cp_insn *insn) {
  (void)self;
  printf("[model] execute %08x lanes %u vlen %u\n", insn->bits, context->num_lanes(context->ctx), context->vlen_bits(context->ctx));
  fflush(stdout);
#ifdef BAD_LANE
  context->vreg(context->ctx, context->num_lanes(context->ctx), 0, 0);
#endif
#ifdef BAD_REGISTER
  context->read_xreg(context->ctx, 32);
#endif
#ifdef READ_CSR
  printf("[model] frm %llu vtype %llx\n", (unsigned long long)context->read_csr(context->ctx, 0x002),
         (unsigned long long)context->read_csr(context->ctx, 0xc21));
  fflush(stdout);
#endif
#ifdef BAD_CSR
  context->read_csr(context->ctx, 0x800);
#endif
}

static const cp_descriptor descriptor = {
    .abi_version = ABI,
    .name = "fork_test",
    .encodings = encodings,
    .num_encodings = 1,
    .create = create,
    .destroy = destroy,
#ifndef NO_EXECUTE
    .execute = execute,
#endif
};

__attribute__((visibility("default"))) const cp_descriptor *cp_get_descriptor(void) {
#ifdef NO_DESCRIPTOR
  return NULL;
#else
  return &descriptor;
#endif
}
