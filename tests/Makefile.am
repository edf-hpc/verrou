
include $(top_srcdir)/Makefile.tool-tests.am

SUBDIRS = .
DIST_SUBDIRS = .

dist_noinst_SCRIPTS = filter_stderr filter_stdout filter_iomatch_count filter_panic

EXTRA_DIST = \
	clreq.vgtest      clreq.stderr.exp      clreq.stdout.exp \
	clreq_both.vgtest clreq_both.stderr.exp clreq_both.stdout.exp \
	clreq_soft.vgtest clreq_soft.stderr.exp clreq_soft.stdout.exp \
	sum1.vgtest       sum1.stderr.exp       sum1.stdout.exp  \
	sum2.vgtest       sum2.stderr.exp       sum2.stdout.exp  \
	sum3.vgtest       sum3.stderr.exp       sum3.stdout.exp  \
	seed.vgtest       seed.stderr.exp       seed.stdout.exp  \
	naninf-rnd.vgtest naninf-rnd.stderr.exp naninf-rnd.stdout.exp naninf-rnd.stdout.exp.aarch64 \
	naninf-vec.vgtest naninf-vec.stderr.exp naninf-vec.stdout.exp naninf-vec.stderr.exp.aarch64 \
	accuClreq1.vgtest accuClreq1.stderr.exp accuClreq1.stdout.exp  \
	accuClreq2.vgtest accuClreq2.stderr.exp accuClreq2.stdout.exp \
	accuClreq3.vgtest accuClreq3.stderr.exp accuClreq3.stdout.exp  \
	accuClreq4.vgtest accuClreq4.stderr.exp accuClreq4.stdout.exp \
	accuClreq5.vgtest accuClreq5.stderr.exp accuClreq5.stdout.exp \
	denorm1.vgtest    denorm1.stderr.exp    denorm1.stdout.exp denorm1.stderr.exp.aarch64 \
	denorm2.vgtest    denorm2.stderr.exp    denorm2.stdout.exp \
	denorm3.vgtest    denorm3.stderr.exp    denorm3.stdout.exp \
	denorm4.vgtest    denorm4.stderr.exp    denorm4.stdout.exp denorm4.post.exp denorm4.post.exp.arm64 \
	env-vprec-daz-ftz.vgtest env-vprec-daz-ftz.stderr.exp env-vprec-daz-ftz.stdout.exp \
        test_det_nearness_comdet.stderr.exp test_det_nearness_comdet.stdout.exp  test_det_nearness_comdet.vgtest \
	test_det_nearness_scomdet.stderr.exp test_det_nearness_scomdet.stdout.exp  test_det_nearness_scomdet.vgtest \
	test_det_nearness_det.stderr.exp test_det_nearness_det.stdout.exp test_det_nearness_det.vgtest \
	test_det_random_comdet.stderr.exp test_det_random_comdet.stdout.exp  test_det_random_comdet.vgtest \
	test_det_random_scomdet.stderr.exp test_det_random_scomdet.stdout.exp  test_det_random_scomdet.vgtest \
	test_det_random_det.stderr.exp test_det_random_det.stdout.exp  test_det_random_det.vgtest \
	test_det_sr_monotonic.stderr.exp test_det_sr_monotonic.stdout.exp  test_det_sr_monotonic.vgtest \
	test_det_sr_smonotonic.stderr.exp test_det_sr_smonotonic.stdout.exp  test_det_sr_smonotonic.vgtest \
	libmtest-withlibm.stderr.exp libmtest-withlibm.stdout.exp libmtest-withlibm.vgtest libmtest-withlibm.stderr.exp.aarch64 \
	libmtest-withoutlibm.stderr.exp libmtest-withoutlibm.stdout.exp libmtest-withoutlibm.vgtest \
	seed_random_det.aarch64.stderr.exp seed_random_det.aarch64.stdout.exp seed_random_det.aarch64.vgtest \
	seed_random_det.x86_64.stderr.exp seed_random_det.x86_64.stdout.exp seed_random_det.x86_64.vgtest \
	test_libm_random.stderr.exp test_libm_random.stderr.exp.aarch64 test_libm_random.stdout.exp test_libm_random.vgtest \
	test_libm_random_det.stderr.exp test_libm_random_det.stderr.exp.aarch64 test_libm_random_det.stdout.exp test_libm_random_det.stdout.exp.aarch64 test_libm_random_det.vgtest \
	test_libm_random_scomdet.stderr.exp test_libm_random_scomdet.stderr.exp.aarch64 test_libm_random_scomdet.stdout.exp test_libm_random_scomdet.vgtest \
	hardSoftClreq1.stderr.exp hardSoftClreq1.stdout.exp hardSoftClreq1.vgtest \
	hardSoftClreq2.stderr.exp hardSoftClreq2.stdout.exp hardSoftClreq2.vgtest \
	hardSoftClreq3.stderr.exp hardSoftClreq3.stdout.exp hardSoftClreq3.vgtest iomatch.script \
	hardSoftClreqDouble1.stderr.exp hardSoftClreqDouble1.stdout.exp hardSoftClreqDouble1.vgtest \
	hardSoftClreqDouble2.stderr.exp hardSoftClreqDouble2.stdout.exp hardSoftClreqDouble2.vgtest \
	hardSoftClreqDouble3.stderr.exp hardSoftClreqDouble3.stdout.exp hardSoftClreqDouble3.vgtest \
	libmtest_float_conv1.stderr.exp libmtest_float_conv1.stdout.exp libmtest_float_conv1.vgtest libmtest_float_conv1.stderr.exp.aarch64 \
	libmtest_float_conv2.stderr.exp libmtest_float_conv2.stdout.exp libmtest_float_conv2.vgtest libmtest_float_conv2.stderr.exp.aarch64 \
	naninf-unfused.stderr.exp naninf-unfused.stdout.exp naninf-unfused.vgtest naninf-unfused.stderr.exp.aarch64 \
	unfused-soft.stderr.exp unfused-soft.stdout.exp unfused-soft.vgtest \
	denorm-sign-error-upward.stderr.exp denorm-sign-error-upward.stdout.exp denorm-sign-error-upward.vgtest \
	denorm-sign-error-downward.stderr.exp denorm-sign-error-downward.stdout.exp denorm-sign-error-downward.vgtest \
	denorm-sign-error-random.stderr.exp denorm-sign-error-random.stdout.exp denorm-sign-error-random.vgtest \
	random-instr-libm.stderr.exp random-instr-libm.stdout.exp random-instr-libm.post.exp random-instr-libm.vgtest random-instr-libm-check.sh \
	random-instr.stderr.exp random-instr.stdout.exp random-instr.post.exp random-instr.vgtest random-instr-exclude.sh \
	monitor-instrumentation.stderr.exp monitor-instrumentation.vgtest \
	monitor-rounding.stderr.exp monitor-rounding.vgtest \
	iomatch-file.stderr.exp iomatch-file.stdout.exp iomatch-file.vgtest iomatch-file.script \
	iomatch-close.stderr.exp iomatch-close.stdout.exp iomatch-close.vgtest iomatch-close.script \
	iomatch-exit.stderr.exp iomatch-exit.stdout.exp iomatch-exit.post.exp iomatch-exit.vgtest iomatch-exit.script \
	iomatch-nomatch.stderr.exp iomatch-nomatch.stdout.exp iomatch-nomatch.vgtest iomatch-nomatch.script \
	iomatch-panic-init.stderr.exp iomatch-panic-init.stdout.exp iomatch-panic-init.vgtest iomatch-panic-init.script \
	iomatch-user-error.stderr.exp iomatch-user-error.stdout.exp iomatch-user-error.vgtest iomatch-user-error.script \
	mcaquad-sqrt-back.stderr.exp mcaquad-sqrt-back.stdout.exp mcaquad-sqrt-back.vgtest \
	suppression-nan.stderr.exp suppression-nan.vgtest suppression-nan.supp \
	suppression-denorm.stderr.exp suppression-denorm.vgtest suppression-denorm.supp \
	gen-source-lines.stderr.exp gen-source-lines.stdout.exp gen-source-lines.post.exp gen-source-lines.vgtest \
	nearest-client-rounding.stderr.exp nearest-client-rounding.stdout.exp nearest-client-rounding.vgtest \
	nearest-client-rounding2.stderr.exp nearest-client-rounding2.stdout.exp nearest-client-rounding2.vgtest \
	test_unfusedfma1.stderr.exp test_unfusedfma1.stdout.exp test_unfusedfma1.vgtest \
	test_unfusedfma2.stderr.exp test_unfusedfma2.stdout.exp test_unfusedfma2.vgtest \
	test_unfusedfma3.stderr.exp test_unfusedfma3.stdout.exp test_unfusedfma3.vgtest \
	test_unfusedfma4.stderr.exp test_unfusedfma4.stdout.exp test_unfusedfma4.vgtest

check_PROGRAMS = clreq accuClreq sum libmtest hardSoftClreq hardSoftClreqDouble libmtest_float_conv

check_PROGRAMS += naninf
naninf_SOURCES = naninf.cxx

check_PROGRAMS += naninf-vec
naninf_vec_SOURCES = naninf-vec.c

check_PROGRAMS += naninf-unfused
naninf_unfused_SOURCES = naninf-unfused.cxx
check_PROGRAMS += unfused-soft
unfused_soft_SOURCES = unfused-soft.cxx
check_PROGRAMS += denorm-sign-error
denorm_sign_error_SOURCES = denorm-sign-error.c
check_PROGRAMS += random-instr
random_instr_SOURCES = random-instr.c
check_PROGRAMS += random-instr-libm
random_instr_libm_SOURCES = random-instr-libm.c
check_PROGRAMS += monitor-instrumentation
monitor_instrumentation_SOURCES = monitor-instrumentation.c
check_PROGRAMS += monitor-rounding
monitor_rounding_SOURCES = monitor-rounding.c
check_PROGRAMS += iomatch-file
iomatch_file_SOURCES = iomatch-file.c
check_PROGRAMS += mcaquad-sqrt-back
mcaquad_sqrt_back_SOURCES = mcaquad-sqrt-back.c
check_PROGRAMS += suppression
suppression_SOURCES = suppression.c
check_PROGRAMS += gen-source-lines
gen_source_lines_SOURCES = gen-source-lines.c
check_PROGRAMS += nearest-client-rounding
nearest_client_rounding_SOURCES = nearest-client-rounding.cxx

check_PROGRAMS += denorm
denorm_SOURCES = denorm.cxx

check_PROGRAMS += test_det test_libm test_unfusedfma
test_det_SOURCES = test_det.cxx
test_libm_SOURCES = test_libm.cxx
test_unfusedfma_SOURCES = test_unfusedfma.cxx

VERROU_FLAG = -O0 -g3 -fno-builtin @vg_test_no_avx512f_flag@
if HAVE_VERROU_FMA_INTRIN
VERROU_FLAG += @vg_test_mfma_flag@ -DUSE_VERROU_FMA
endif
AM_CFLAGS   += $(AM_FLAG_M3264_PRI)  $(VERROU_FLAG)
AM_CXXFLAGS += $(AM_FLAG_M3264_PRI)  -std=c++11 $(VERROU_FLAG)
# --as-needed (default of Debian and Ubuntu, not of RHEL): the libm only in
# the tests that use it, otherwise its automatic exclusion changes stderr
AM_LDFLAGS = -Wl,--as-needed
LDADD  =  -lm
