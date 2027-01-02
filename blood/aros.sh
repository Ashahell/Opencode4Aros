#!/bin/sh
# aros.sh TARGET - link the AROS app, OCUpdate, oclive, lh5test and the lock tests with the
# three Blood modules (the diff, blood/bd.blood; the event-stream parser, blood/bs.blood; the
# -lh5- decoder, blood/bl.blood) in place of the C ones, after `make aros`.
# TARGET: aros-x86_64 or aros-x86_64-dell.
#
# Output in build/blood/TARGET: OpenCode, OpenCode.c-parser, OCUpdate, OCUpdate.c-parser,
# oclive, lh5test, locktest, locktest-nolock (no lock: it must fail, and may crash, so only
# in a VM), the Blood library and its own header (the two targets' headers differ), the glue
# objects, the -DOC_BLOOD oc_update.o and the Blood runtime. Nothing in build/aros* changes:
# C is the default, and no release uses this.
#
# Checks, as in spikes/s17-blood-sse/app.sh: this link line without the Blood parts makes the
# Makefile's app and OCUpdate byte for byte; in every Blood program bd_parse, bs_step,
# oc_lh5_unpack, bl_init and bl_unpack are present and oc_lha_unpack is defined exactly once
# (libocore.a holds the C oc_update.o, so the -DOC_BLOOD one goes before the library and its
# member is never pulled in); the two .c-parser programs hold no Blood symbol; then
# ci/aros-gates.sh, aros_lint (0 ERR) and reloc32.py. The programs are built, not run here.
#
# AROS_SDKROOT and AROS_DEPS: ci/aros-env.sh keeps values already set, so the Dell lane passes
# its own (G8); the pattern script's default (build/sdk-dell) applies only when nothing is set.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/.." && pwd)
cd "$root"
T=${1:?usage: aros.sh aros-x86_64|aros-x86_64-dell}
case $T in
aros-x86_64) O=build/aros ;;
aros-x86_64-dell) O=build/aros-dell; export AROS_SDKROOT=${AROS_SDKROOT:-$root/build/sdk-dell} ;;
*) echo "unknown target $T"; exit 1 ;;
esac
. ci/aros-env.sh
F=$HOME/Work/blood-aros/aros
D=build/blood/$T
[ -f "$O/libocore.a" ] || { echo "no $O/libocore.a: run 'make aros' first"; exit 1; }
[ -f "$O/app/OpenCode" ] || { echo "no $O/app/OpenCode: run 'make aros' first"; exit 1; }
rm -rf "$D"; mkdir -p "$D"
var() { make -s --no-print-directory -f Makefile -f - print-var <<X
print-var: ; @echo \$($1)
X
}
INC="$(var ACFLAGS) -I$AROS_DEPS/include"
SRC="app/aros/opencode.c app/aros/transcript.c app/aros/diffview.c app/aros/cs.c $(var APP_SRC)"
LIBS="-L$O -locore -lcurl -lssl -L$AROS_DEPS/lib -ljansson -lcrypto -lz"
REF="-Doc_sse_init=ref_sse_init -Doc_sse_feed=ref_sse_feed -Doc_sse_reset=ref_sse_reset -Doc_sse_free=ref_sse_free"

# Blood's runtime for this SDK, and the library (one Blood build at a time, BLOOD_JOBS=2)
for f in core unsupported; do "$AROS_CC" $AROS_CFLAGS -c "$F/rt/$f.c" -o "$D/rt_$f.o"; done
(cd blood && AROS_SDKROOT=$AROS_SDKROOT BLOOD_JOBS=2 "$F/bin/aros-blood" build --staticlib --emit-header "$root/$D/ocb.h" -o "$root/$D/libocb.a")
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -Iapp -Iocore/include -I"$D" -c blood/glue_diff.c -o "$D/glue_diff.o"
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -Iocore/include -I"$AROS_DEPS/include" -I"$D" -c blood/glue_sse.c -o "$D/glue_sse.o"
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -Iblood -I"$D" -c blood/glue_lh5.c -o "$D/glue_lh5.o"
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -Iocore/include -I"$AROS_DEPS/include" -I"$D" -c blood/glue_ws.c -o "$D/glue_ws.o"
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -Iocore/include -Iocore/gen -I"$AROS_DEPS/include" -I"$D" -c blood/glue_update.c -o "$D/glue_update.o"
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -Iocore/include -I"$AROS_DEPS/include" -I"$D" -c blood/glue_conn.c -o "$D/glue_conn.o"
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -Iocore/include -I"$AROS_DEPS/include" -I"$D" -c blood/glue_app.c -o "$D/glue_app.o"
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -Iocore/include -Iapp -I"$AROS_DEPS/include" -I"$D" -c blood/glue_view.c -o "$D/glue_view.o"
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -Iocore/include -I"$AROS_DEPS/include" -I"$D" -c blood/glue_local.c -o "$D/glue_local.o"
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -Iapp -I"$AROS_DEPS/include" -I"$D" -c blood/glue_form.c -o "$D/glue_form.o"
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -Iocore/include -I"$AROS_DEPS/include" -I"$D" -c blood/glue_rt.c -o "$D/glue_rt.o"
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -Iocore/include -I"$AROS_DEPS/include" -I"$D" -c blood/glue_store.c -o "$D/glue_store.o"
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -DOC_BLOOD -Iocore/include -I"$AROS_DEPS/include" -I"$D" -c blood/glue_mfs.c -o "$D/glue_mfs.o"
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -Iocore/include -I"$AROS_DEPS/include" -I"$D" -c blood/glue_net.c -o "$D/glue_net.o"
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -Iocore/include -Iocore/gen -Iapp -I"$AROS_DEPS/include" -I"$D" -c blood/glue_rexx.c -o "$D/glue_rexx.o"
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -I"$D" -c blood/glue_gui.c -o "$D/glue_gui.o"
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -c blood/ocb_lock.c -o "$D/ocb_lock.o"
# -DOC_BLOOD leaves the oc_conn policy out of oc_sse.c: glue_conn (be_conn_*)
# is the only definition, as with the host BLOOD=1 build
"$AROS_CC" $AROS_CFLAGS $INC $REF -DOC_BLOOD -c ocore/src/oc_sse.c -o "$D/ref.o"
# libocore.a holds the C oc_update.o, so the -DOC_BLOOD one (the decoder out, the calls
# renamed to the glue's oc_lh5_unpack) goes before the library and its member is never pulled
# in; glue and ref come before libocore.a for the same reason with oc_sse.o
"$AROS_CC" $AROS_CFLAGS $INC -DOC_BLOOD -c ocore/src/oc_update.c -o "$D/oc_update.o"
# likewise for oc_ws: the -DOC_BLOOD one (URL builder out) goes before
# libocore, so its member is never pulled and glue_ws is the only oc_ws_url
"$AROS_CC" $AROS_CFLAGS $INC -DOC_BLOOD -c ocore/src/oc_ws.c -o "$D/oc_ws.o"
# likewise for oc_local: the document operations go through glue_local
"$AROS_CC" $AROS_CFLAGS $INC -DOC_BLOOD -c ocore/src/oc_local.c -o "$D/oc_local.o"
# likewise for oc_rt: oc_call's error decision goes through glue_rt
"$AROS_CC" $AROS_CFLAGS $INC -DOC_BLOOD -c ocore/src/oc_rt.c -o "$D/oc_rt.o"
# likewise for oc_mfs: the file-call decisions go through glue_mfs
"$AROS_CC" $AROS_CFLAGS $INC -DOC_BLOOD -c ocore/src/oc_mfs.c -o "$D/oc_mfs.o"
# likewise for oc_net: the reply/pair/flush decisions go through glue_net
"$AROS_CC" $AROS_CFLAGS $INC -DOC_BLOOD -c ocore/src/oc_net.c -o "$D/oc_net.o"
# -DOC_BLOOD empties app/oc_diff.c and the -lh5- decoder, so the glue objects are the only
# definitions there
BL="$D/glue_diff.o $D/glue_sse.o $D/glue_lh5.o $D/glue_ws.o $D/glue_update.o $D/glue_conn.o $D/glue_app.o $D/glue_view.o $D/glue_local.o $D/glue_form.o $D/glue_rt.o $D/glue_store.o $D/glue_mfs.o $D/glue_net.o $D/glue_gui.o $D/ref.o $D/oc_update.o $D/oc_ws.o $D/oc_local.o $D/oc_rt.o $D/oc_mfs.o $D/oc_net.o $D/ocb_lock.o $D/libocb.a $D/rt_core.o $D/rt_unsupported.o"

app() { "$AROS_CC" $AROS_CFLAGS -Wno-pointer-sign $(var ACFLAGS) -Iapp -Iapp/aros -I"$AROS_DEPS/include" -DOC_UPDATE_TARGET="\"$T\"" \
        $SRC $1 $LIBS -liffparse -llocale $3 -o "$2"; }
app "" "$D/OpenCode.c-parser" ""
cmp "$D/OpenCode.c-parser" "$O/app/OpenCode" || { echo "FAIL: this link line does not make the Makefile's app"; exit 1; }
app "-DOC_BLOOD $BL $D/glue_rexx.o" "$D/OpenCode" -lm
# OCUpdate: the Makefile's link line byte for byte, then the same with the Blood decoder
OCREF="-L$O -locore -lcurl -lssl -L$AROS_DEPS/lib -ljansson -lcrypto -lz"
"$AROS_CC" $AROS_CFLAGS $INC -Iapp -DOC_UPDATE_TARGET="\"$T\"" app/ocupdate.c $OCREF -o "$D/OCUpdate.c-parser"
cmp "$D/OCUpdate.c-parser" "$O/app/OCUpdate" || { echo "FAIL: this link line does not make the Makefile's OCUpdate"; exit 1; }
"$AROS_CC" $AROS_CFLAGS $INC -Iapp -DOC_UPDATE_TARGET="\"$T\"" -DOC_BLOOD app/ocupdate.c $BL $OCREF -lm -o "$D/OCUpdate"
"$AROS_CC" $AROS_CFLAGS $INC tests/live/oclive.c $BL $LIBS -lm -o "$D/oclive"
# lh5test: the C and the Blood -lh5- decoders compared on the same inputs. It includes
# ocore/src/oc_update.c itself (no -DOC_BLOOD), so it takes the C decoder from there and the
# Blood one from the glue; built here, not run (the encoder needs a host)
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra $INC -Iblood -I"$D" blood/lh5test.c blood/glue_lh5.c blood/ocb_lock.c ocore/src/oc_noise.c ocore/src/oc_sys.c "$D/libocb.a" "$D/rt_core.o" "$D/rt_unsupported.o" $OCREF -lm -o "$D/lh5test"
# the test programs get a lock that counts the tasks inside Blood; the app's does not
for v in locktest locktest-nolock; do
  X=-DOCB_TEST; [ $v = locktest ] || X="$X -DOCB_NO_LOCK"
  "$AROS_CC" $AROS_CFLAGS -Wall -Wextra $X -c blood/ocb_lock.c -o "$D/ocb_lock-$v.o"
  "$AROS_CC" $AROS_CFLAGS $INC $X -Iapp -Iblood blood/locktest.c $(echo "$BL" | sed "s#/ocb_lock\.o#/ocb_lock-$v.o#") $LIBS -lm -o "$D/$v"
done

NM=$AROS_TOOLCHAIN/bin/llvm-nm
for f in OpenCode OCUpdate oclive locktest locktest-nolock; do
  "$NM" "$D/$f" | grep -q ' bd_parse$' || { echo "FAIL $f: no bd_parse"; exit 1; }
  "$NM" "$D/$f" | grep -q ' bs_step$' || { echo "FAIL $f: no bs_step"; exit 1; }
  "$NM" "$D/$f" | grep -q ' bw_url$' || { echo "FAIL $f: no bw_url"; exit 1; }
  for sym in bu_version_cmp bu_host_check bu_cfg_field bu_cfg_check bu_feed_url ba_parse_args; do
    "$NM" "$D/$f" | grep -q " $sym\$" || { echo "FAIL $f: no $sym"; exit 1; }
  done
  for sym in oc_diff_parse oc_diff_text oc_diff_free oc_sse_init oc_sse_feed oc_sse_reset oc_sse_free oc_event_merge oc_ws_url oc_update_cfg_set oc_update_feed_url oc_version_cmp oc_update_host_check oc_update_parse_args oc_local_set_server oc_local_pick oc_local_set_pick oc_local_remove_server oc_form_defaults oc_form_shown oc_form_check oc_form_reply oc_form_parse oc_conn_init oc_conn_poll oc_conn_opened oc_conn_activity oc_conn_connected oc_conn_closed oc_conn_deadline session_path file_url model_ref app_diff_turn_url app_diff_working_url app_info_url app_location_url app_worktree_url app_relist_url app_mcp_url app_list_dir_url app_read_file_url app_permit_url app_permit_decision_ok oc_view_transcript oc_view_transcript_tools oc_view_history_push oc_view_anchor_at oc_view_count oc_view_location_resolve oc_view_session_choice oc_view_used_choice oc_view_tool_summary oc_view_tool oc_view_last_reply oc_view_status oc_view_permission oc_view_pending oc_view_mcp oc_view_providers oc_view_plugins oc_view_vcs_files oc_view_vcs oc_view_usage oc_view_integration_credential oc_view_integration_takes_key oc_view_integrations oc_view_worktrees oc_view_rows oc_view_rows_at oc_view_agents oc_view_models oc_view_projects oc_view_commands oc_view_locations oc_view_project_dir oc_view_parse_command oc_view_tab_label oc_mfs_native oc_mfs_posix oc_b64_encode oc_b64_decode oc_mfs_create oc_mfs_call app_tab_index app_open_tab app_tab_next app_close_tab app_connection_word app_classify app_pending_forms app_watch app_reply_ok app_kind_name app_reply_error app_def_model app_server_version app_info_data app_projects_entry; do
    [ "$("$NM" "$D/$f" | grep -c " $sym\$")" = 1 ] || { echo "FAIL $f: $sym not defined exactly once"; exit 1; }
  done
  for sym in bv_transcript bv_history_push bv_anchor_at bv_count bv_status bv_permission bv_pending bv_last_reply bv_tool bv_tool_summary bv_session_choice bv_used_choice bv_location_resolve bv_mcp bv_providers bv_plugins bv_vcs_files bv_integrations bv_worktrees bv_vcs bv_usage bv_integration_credential bv_integration_takes_key bv_store_rows bv_store_agents bv_store_models bv_store_projects bv_store_commands bv_store_locations bv_store_project_dir bv_store_parse_command bv_store_tab_label bx_decide; do
    "$NM" "$D/$f" | grep -q " $sym\$" || { echo "FAIL $f: no $sym"; exit 1; }
  done
  for sym in bo_set_server bo_set_pick bo_remove_server bo_pick bf_defaults bf_shown bf_check bf_reply bf_parse; do
    "$NM" "$D/$f" | grep -q " $sym\$" || { echo "FAIL $f: no $sym"; exit 1; }
  done
  for sym in bz_connection_word bz_tab_index bz_open_tab bz_tab_next bz_close_tab bz_close_next bz_classify bz_pending_forms bz_watch; do
    "$NM" "$D/$f" | grep -q " $sym\$" || { echo "FAIL $f: no $sym"; exit 1; }
  done
  for sym in bb_kind_name bb_ok bb_reply_error bb_def_model bb_server_version bb_info_data bb_projects_entry; do
    "$NM" "$D/$f" | grep -q " $sym\$" || { echo "FAIL $f: no $sym"; exit 1; }
  done
  for sym in bm_native bm_posix bm_b64_encode bm_b64_decode bm_plan bm_kind bm_info bm_read_range bm_errno_kind bm_move_dest bm_parent bm_join bm_base_name; do
    "$NM" "$D/$f" | grep -q " $sym\$" || { echo "FAIL $f: no $sym"; exit 1; }
  done
  for sym in be_merge be_conn_init be_conn_poll be_conn_opened be_conn_activity be_conn_connected be_conn_closed be_conn_deadline; do
    "$NM" "$D/$f" | grep -q " $sym\$" || { echo "FAIL $f: no $sym"; exit 1; }
  done
  for sym in bg_cs_trim bg_block_of bg_wrap_word bg_cell_kind bg_at_word; do
    "$NM" "$D/$f" | grep -q " $sym\$" || { echo "FAIL $f: no $sym"; exit 1; }
  done
done
[ "$("$NM" "$D/OpenCode" | grep -c ' oc_rexx_run$')" = 1 ] || { echo "FAIL OpenCode: oc_rexx_run not defined exactly once"; exit 1; }
# the -lh5- decoder: oc_lha_unpack once (from the -DOC_BLOOD oc_update.o, not libocore's),
# the Blood decoder present; the C-parser programs hold no Blood symbol at all
for f in OpenCode OCUpdate; do
  [ "$("$NM" "$D/$f" | grep -c ' oc_lha_unpack$')" = 1 ] || { echo "FAIL $f: oc_lha_unpack not defined exactly once"; exit 1; }
  for sym in oc_lh5_unpack bl_init bl_unpack; do
    "$NM" "$D/$f" | grep -q " $sym\$" || { echo "FAIL $f: no $sym"; exit 1; }
  done
done
for f in OpenCode.c-parser OCUpdate.c-parser; do
  if "$NM" "$D/$f" | grep -qE ' (bd_parse|bs_step|bl_init|bl_unpack|oc_lh5_unpack)$'; then echo "FAIL: Blood in $f"; exit 1; fi
  "$NM" "$D/$f" | grep -q ' oc_lha_unpack$' || { echo "FAIL $f: no oc_lha_unpack"; exit 1; }
done
if "$NM" "$D/OpenCode" | grep -q ' ocb_max_inside$'; then echo "FAIL: the app has the test lock"; exit 1; fi
ALL="$D/OpenCode $D/OCUpdate $D/OCUpdate.c-parser $D/oclive $D/lh5test $D/locktest $D/locktest-nolock"
ci/aros-gates.sh "$D/OpenCode" "$D/OCUpdate" "$D/OCUpdate.c-parser" "$D/oclive" "$D/lh5test" "$D/locktest" "$D/locktest-nolock"
python3 -I "$HOME/.agents/skills/aros-architecture/aros_lint.py" $ALL
for f in OpenCode OCUpdate OCUpdate.c-parser oclive lh5test locktest locktest-nolock; do python3 -I "$F/tests/reloc32.py" "$D/$f"; done
ls -l "$D/OpenCode.c-parser" "$D/OpenCode" "$D/OCUpdate.c-parser" "$D/OCUpdate" "$D/lh5test"
echo "PASS aros.sh $T"
