#!/usr/bin/env bash
###############################################################################
# SARndbox freeze-detecting watchdog.
###############################################################################

# CONFIG (env-overridable)
CHECK_INTERVAL="${CHECK_INTERVAL:-15}"
PROBE_TIMEOUT="${PROBE_TIMEOUT:-8}"
PROBE_FAILS_BEFORE_RESTART="${PROBE_FAILS_BEFORE_RESTART:-2}"
BOOT_GRACE="${BOOT_GRACE:-45}"
RELAUNCH_BACKOFF="${RELAUNCH_BACKOFF:-30}"
MAX_CONSECUTIVE_LAUNCH_FAILURES="${MAX_CONSECUTIVE_LAUNCH_FAILURES:-5}"
RESTORE_SCRIPT="${RESTORE_SCRIPT:-}"
APP_LOG_WAS_SET=0
[ "${APP_LOG+x}" ] && APP_LOG_WAS_SET=1
APP_LOG="${APP_LOG:-/tmp/sandbox-watchdog-app.log}"
WATCHDOG_LOG="${WATCHDOG_LOG:-/tmp/sandbox-watchdog.log}"
# Kinect stream health: N new "Error submitting USB transfer" lines in one
# check cycle = camera dying inside a responsive app -> restart.
KINECT_ERR_THRESHOLD="${KINECT_ERR_THRESHOLD:-3}"
KINECT_ERR_PATTERN="Error submitting USB transfer"

set -u
set -o pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd -P)"
FIFO_PATH="$REPO_ROOT/bin/pipe.fifo"
LOCK_DIR="/tmp/sandbox-watchdog.lock"
STATE_FILE="/tmp/sandbox-watchdog.state"
UNKNOWN_PATTERN="Unrecognized control pipe command watchdogPing"
PING_COMMAND="watchdogPing"
DRY_RUN=0
STATUS_ONLY=0
APP_LOG_KNOWN=0
LAUNCHER_PID=""
LAST_PROBE_RESULT="none"
LAST_PROBE_DETAIL=""

usage() {
	printf 'Usage: %s [--dry-run|--status]\n' "$0"
}

timestamp() {
	date '+%Y-%m-%d %H:%M:%S%z'
}

log_line() {
	local message="$1"
	local line
	line="$(timestamp) $message"
	if [ "$DRY_RUN" -eq 1 ] || [ "$STATUS_ONLY" -eq 1 ]; then
		printf '%s\n' "$line"
	else
		printf '%s\n' "$line" >> "$WATCHDOG_LOG"
	fi
}

die() {
	log_line "ERROR: $1"
	exit 1
}

acquire_lock() {
	local old_pid
	if mkdir "$LOCK_DIR" 2>/dev/null; then
		printf '%s\n' "$$" > "$LOCK_DIR/pid"
		trap 'rm -rf "$LOCK_DIR"' EXIT
		return 0
	fi

	old_pid="$(cat "$LOCK_DIR/pid" 2>/dev/null || true)"
	if [ -n "$old_pid" ] && kill -0 "$old_pid" 2>/dev/null; then
		die "another sandbox-watchdog.sh is already running as pid $old_pid"
	fi

	rm -rf "$LOCK_DIR"
	if mkdir "$LOCK_DIR" 2>/dev/null; then
		printf '%s\n' "$$" > "$LOCK_DIR/pid"
		trap 'rm -rf "$LOCK_DIR"' EXIT
		return 0
	fi

	die "could not acquire watchdog lock $LOCK_DIR"
}

sarndbox_pids() {
	pgrep -x SARndbox 2>/dev/null || true
}

primary_pid() {
	sarndbox_pids | sort -n | head -1
}

pid_state() {
	local pid="$1"
	awk '/^State:/ {print $2; exit}' "/proc/$pid/status" 2>/dev/null || true
}

pid_wchan() {
	local pid="$1"
	cat "/proc/$pid/wchan" 2>/dev/null || printf 'unknown'
}

pid_cmdline() {
	local pid="$1"
	tr '\0' ' ' < "/proc/$pid/cmdline" 2>/dev/null | sed 's/ $//'
}

find_adopted_app_log() {
	local pid="$1"
	local target clean

	target="$(readlink "/proc/$pid/fd/1" 2>/dev/null || true)"
	clean="${target% (deleted)}"
	if [ -n "$clean" ] && [ -f "$clean" ] && [ -r "$clean" ]; then
		APP_LOG="$clean"
		APP_LOG_KNOWN=1
		log_line "adopted SARndbox pid $pid; using stdout log $APP_LOG"
		return 0
	fi

	if [ "$APP_LOG_WAS_SET" -eq 1 ] && [ -f "$APP_LOG" ] && [ -r "$APP_LOG" ]; then
		APP_LOG_KNOWN=1
		log_line "adopted SARndbox pid $pid; using APP_LOG from environment: $APP_LOG"
		return 0
	fi

	APP_LOG_KNOWN=0
	log_line "WARNING: adopted SARndbox pid $pid but could not locate a readable stdout log; primary pipe-response probe disabled"
	return 1
}

pattern_count() {
	local pattern="$1"
	local count
	count="$(grep -F -c -- "$pattern" "$APP_LOG" 2>/dev/null || true)"
	if [[ "$count" =~ ^[0-9]+$ ]]; then
		printf '%s\n' "$count"
	else
		printf '0\n'
	fi
}

nonblocking_fifo_write() {
	local payload="$1"
	python3 - "$FIFO_PATH" "$payload" <<'PY'
import errno
import os
import sys

path = sys.argv[1]
payload = sys.argv[2].encode("utf-8")

try:
    fd = os.open(path, os.O_WRONLY | os.O_NONBLOCK)
except OSError as exc:
    print(f"os.open({path!r}, O_WRONLY|O_NONBLOCK) failed: {exc.strerror}", file=sys.stderr)
    sys.exit(1)

try:
    while payload:
        try:
            written = os.write(fd, payload)
        except BlockingIOError:
            print(f"os.write({path!r}) would block", file=sys.stderr)
            sys.exit(1)
        payload = payload[written:]
finally:
    os.close(fd)
PY
}

run_primary_probe() {
	local epoch command before_count deadline now after_count write_error

	if [ ! -p "$FIFO_PATH" ]; then
		LAST_PROBE_RESULT="fail"
		LAST_PROBE_DETAIL="fifo missing: $FIFO_PATH"
		return 1
	fi
	if [ ! -r "$APP_LOG" ]; then
		LAST_PROBE_RESULT="fail"
		LAST_PROBE_DETAIL="app log not readable: $APP_LOG"
		return 1
	fi

	epoch="$(date +%s)"
	command="$PING_COMMAND $epoch"
	before_count="$(pattern_count "$UNKNOWN_PATTERN")"

	write_error="$(nonblocking_fifo_write "$command"$'\n' 2>&1)"
	if [ $? -ne 0 ]; then
		LAST_PROBE_RESULT="fail"
		LAST_PROBE_DETAIL="nonblocking fifo write failed: $write_error"
		return 1
	fi

	deadline=$(( $(date +%s) + PROBE_TIMEOUT ))
	while :; do
		if grep -F -- "$command" "$APP_LOG" >/dev/null 2>&1; then
			LAST_PROBE_RESULT="ok"
			LAST_PROBE_DETAIL="matched echoed ping token: $command"
			return 0
		fi

		after_count="$(pattern_count "$UNKNOWN_PATTERN")"
		if [ "$after_count" -gt "$before_count" ]; then
			LAST_PROBE_RESULT="ok"
			LAST_PROBE_DETAIL="matched new unknown-command line: $UNKNOWN_PATTERN"
			return 0
		fi

		now="$(date +%s)"
		if [ "$now" -ge "$deadline" ]; then
			break
		fi
		sleep 1
	done

	LAST_PROBE_RESULT="fail"
	LAST_PROBE_DETAIL="no response in $PROBE_TIMEOUT seconds for $command"
	return 1
}

run_fallback_probe() {
	local pid="$1"
	local state wchan
	state="$(pid_state "$pid")"
	wchan="$(pid_wchan "$pid")"

	case "$state" in
		T|t|Z)
			LAST_PROBE_RESULT="fail"
			LAST_PROBE_DETAIL="fallback proc check failed: state=$state wchan=$wchan"
			return 1
			;;
		*)
			LAST_PROBE_RESULT="ok"
			LAST_PROBE_DETAIL="fallback proc check only: state=${state:-unknown} wchan=$wchan"
			return 0
			;;
	esac
}

write_state() {
	local pid="$1"
	[ "$DRY_RUN" -eq 1 ] && return 0
	{
		printf 'last_probe=%s\n' "$LAST_PROBE_RESULT"
		printf 'last_probe_detail=%s\n' "$LAST_PROBE_DETAIL"
		printf 'last_probe_at=%s\n' "$(timestamp)"
		printf 'pid=%s\n' "$pid"
	} > "$STATE_FILE.tmp"
	mv "$STATE_FILE.tmp" "$STATE_FILE"
}

log_postmortem() {
	local pid="$1"
	log_line "postmortem: pid=$pid state=$(pid_state "$pid") wchan=$(pid_wchan "$pid")"
	if [ "$APP_LOG_KNOWN" -eq 1 ] && [ -f "$APP_LOG" ]; then
		log_line "postmortem: last 5 APP_LOG lines from $APP_LOG:"
		tail -n 5 "$APP_LOG" 2>/dev/null | while IFS= read -r line; do
			log_line "postmortem APP_LOG: $line"
		done
	else
		log_line "postmortem: APP_LOG unknown/unreadable"
	fi
}

sleep_100000_pids() {
	local proc pid cmd
	for proc in /proc/[0-9]*; do
		[ -d "$proc" ] || continue
		pid="${proc##*/}"
		cmd="$(pid_cmdline "$pid")"
		if [ "$cmd" = "sleep 100000" ]; then
			printf '%s\n' "$pid"
		fi
	done
}

terminate_sarndbox_and_keepalive() {
	local pids pid remaining keepalives kpids kpid
	pids="$(sarndbox_pids)"
	if [ -n "$pids" ]; then
		log_line "terminating SARndbox pids: $(printf '%s' "$pids" | tr '\n' ' ')"
		for pid in $pids; do
			if [ "$DRY_RUN" -eq 1 ]; then
				log_line "DRY-RUN: would kill -TERM SARndbox pid $pid"
			else
				kill -TERM "$pid" 2>/dev/null || true
			fi
		done

		if [ "$DRY_RUN" -eq 0 ]; then
			sleep 5
			remaining="$(sarndbox_pids)"
			for pid in $remaining; do
				log_line "SARndbox pid $pid still alive after TERM; sending KILL"
				kill -KILL "$pid" 2>/dev/null || true
			done
		fi
	fi

	keepalives="$(sleep_100000_pids)"
	if [ -n "$keepalives" ]; then
		log_line "terminating exact sleep 100000 keepalive pids: $(printf '%s' "$keepalives" | tr '\n' ' ')"
		for kpid in $keepalives; do
			if [ "$DRY_RUN" -eq 1 ]; then
				log_line "DRY-RUN: would kill -TERM sleep 100000 pid $kpid"
			else
				kill -TERM "$kpid" 2>/dev/null || true
			fi
		done

		if [ "$DRY_RUN" -eq 0 ]; then
			sleep 1
			kpids="$(sleep_100000_pids)"
			for kpid in $kpids; do
				log_line "sleep 100000 pid $kpid still alive after TERM; sending KILL"
				kill -KILL "$kpid" 2>/dev/null || true
			done
		fi
	fi
}

launch_app() {
	if [ "$DRY_RUN" -eq 1 ]; then
		log_line "DRY-RUN: would launch bin/trial-shadertoy.sh > $APP_LOG 2>&1 from $REPO_ROOT"
		APP_LOG_KNOWN=1
		return 0
	fi

	log_line "launching bin/trial-shadertoy.sh > $APP_LOG 2>&1"
	(
		cd "$REPO_ROOT" || exit 1
		bin/trial-shadertoy.sh > "$APP_LOG" 2>&1
	) &
	LAUNCHER_PID="$!"
	APP_LOG_KNOWN=1
	log_line "launcher pid $LAUNCHER_PID started"
}

run_restore_script() {
	if [ -z "$RESTORE_SCRIPT" ]; then
		return 0
	fi

	if [ "$DRY_RUN" -eq 1 ]; then
		log_line "DRY-RUN: would run RESTORE_SCRIPT=$RESTORE_SCRIPT"
		return 0
	fi

	log_line "running RESTORE_SCRIPT=$RESTORE_SCRIPT"
	(
		cd "$REPO_ROOT" || exit 1
		if [ -x "$RESTORE_SCRIPT" ]; then
			"$RESTORE_SCRIPT"
		else
			bash "$RESTORE_SCRIPT"
		fi
	) >> "$WATCHDOG_LOG" 2>&1 &
}

restart_path() {
	local reason="$1"
	log_line "restart path: $reason"
	launch_app
}

read_state_value() {
	local key="$1"
	awk -F= -v key="$key" '$1 == key {sub(/^[^=]*=/, ""); print; exit}' "$STATE_FILE" 2>/dev/null || true
}

print_status() {
	local pids pid state wchan last at detail
	pids="$(sarndbox_pids)"
	if [ -z "$pids" ]; then
		printf 'SARndbox pid: none\n'
	else
		for pid in $pids; do
			state="$(pid_state "$pid")"
			wchan="$(pid_wchan "$pid")"
			printf 'SARndbox pid: %s state=%s wchan=%s\n' "$pid" "${state:-unknown}" "$wchan"
		done
	fi
	last="$(read_state_value last_probe)"
	at="$(read_state_value last_probe_at)"
	detail="$(read_state_value last_probe_detail)"
	printf 'last probe: %s%s%s\n' "${last:-none}" "${at:+ at $at}" "${detail:+ ($detail)}"
}

one_cycle_dry_run() {
	local pids pid count
	pids="$(sarndbox_pids)"
	if [ -z "$pids" ]; then
		log_line "DRY-RUN: no SARndbox process found"
		launch_app
		print_status
		return 0
	fi

	count="$(printf '%s\n' "$pids" | sed '/^$/d' | wc -l)"
	pid="$(printf '%s\n' "$pids" | sort -n | head -1)"
	if [ "$count" -gt 1 ]; then
		log_line "WARNING: multiple SARndbox processes found; dry-run checking pid $pid"
	fi

	find_adopted_app_log "$pid" || true
	if [ "$APP_LOG_KNOWN" -eq 1 ]; then
		if run_primary_probe; then
			log_line "DRY-RUN: primary probe ok: $LAST_PROBE_DETAIL"
		else
			log_line "DRY-RUN: primary probe failed: $LAST_PROBE_DETAIL"
			log_line "DRY-RUN: would count this as 1/$PROBE_FAILS_BEFORE_RESTART probe failures"
		fi
	else
		if run_fallback_probe "$pid"; then
			log_line "DRY-RUN: fallback probe ok: $LAST_PROBE_DETAIL"
		else
			log_line "DRY-RUN: fallback probe failed: $LAST_PROBE_DETAIL"
			log_line "DRY-RUN: would count this as 1/$PROBE_FAILS_BEFORE_RESTART probe failures"
		fi
	fi

	print_status
}

KINECT_ERR_SEEN=0
KINECT_ERR_NEW=0

check_kinect_health() {
	# True (0) when the Kinect stream is failing: counts NEW error lines
	# since the previous cycle. Self-heals across log truncation (relaunch).
	local total
	# NB: grep -c prints the count even when it exits 1 (zero matches) —
	# no || fallback, just default an empty result (missing file) to 0.
	total="$(grep -c -- "$KINECT_ERR_PATTERN" "$APP_LOG" 2>/dev/null)"
	[ -n "$total" ] || total=0
	KINECT_ERR_NEW=$((total - KINECT_ERR_SEEN))
	[ "$KINECT_ERR_NEW" -lt 0 ] && KINECT_ERR_NEW=0
	KINECT_ERR_SEEN="$total"
	[ "$KINECT_ERR_NEW" -ge "$KINECT_ERR_THRESHOLD" ]
}

main_loop() {
	local pids pid count now launch_at boot_until consecutive_probe_fails consecutive_launch_fails restore_done first_start elapsed sleep_for

	acquire_lock
	log_line "watchdog started; repo=$REPO_ROOT interval=$CHECK_INTERVAL timeout=$PROBE_TIMEOUT"

	consecutive_probe_fails=0
	consecutive_launch_fails=0
	launch_at=0
	boot_until=0
	restore_done=1
	first_start=1

	pids="$(sarndbox_pids)"
	if [ -z "$pids" ]; then
		launch_app
		launch_at="$(date +%s)"
		boot_until=$((launch_at + BOOT_GRACE))
		restore_done=0
	else
		count="$(printf '%s\n' "$pids" | sed '/^$/d' | wc -l)"
		pid="$(printf '%s\n' "$pids" | sort -n | head -1)"
		if [ "$count" -gt 1 ]; then
			log_line "WARNING: multiple SARndbox processes found; adopting oldest pid $pid for checks"
		fi
		find_adopted_app_log "$pid" || true
	fi

	while :; do
		now="$(date +%s)"
		pid="$(primary_pid)"

		if [ -z "$pid" ]; then
			if [ "$launch_at" -gt 0 ] && [ "$now" -lt "$boot_until" ]; then
				if [ -n "$LAUNCHER_PID" ] && kill -0 "$LAUNCHER_PID" 2>/dev/null && [ $((now - launch_at)) -lt 5 ]; then
					log_line "boot grace: launcher pid $LAUNCHER_PID still starting SARndbox"
					sleep "$CHECK_INTERVAL"
					continue
				fi

				consecutive_launch_fails=$((consecutive_launch_fails + 1))
				log_line "ERROR: SARndbox died during BOOT_GRACE (${consecutive_launch_fails}/${MAX_CONSECUTIVE_LAUNCH_FAILURES})"
				if [ "$consecutive_launch_fails" -ge "$MAX_CONSECUTIVE_LAUNCH_FAILURES" ]; then
					die "SARndbox failed during BOOT_GRACE $consecutive_launch_fails consecutive times; giving up"
				fi
				log_line "waiting RELAUNCH_BACKOFF=$RELAUNCH_BACKOFF before retry"
				sleep "$RELAUNCH_BACKOFF"
				restart_path "boot failure retry"
				launch_at="$(date +%s)"
				boot_until=$((launch_at + BOOT_GRACE))
				restore_done=0
				continue
			fi

			consecutive_probe_fails=0
			restart_path "SARndbox process gone"
			launch_at="$(date +%s)"
			boot_until=$((launch_at + BOOT_GRACE))
			restore_done=0
			sleep 1
			continue
		fi

		if [ "$launch_at" -gt 0 ] && [ "$now" -lt "$boot_until" ]; then
			elapsed=$((now - launch_at))
			if [ "$restore_done" -eq 0 ] && [ $((now - launch_at)) -ge 5 ]; then
				run_restore_script
				restore_done=1
			fi
			log_line "boot grace: pid=$pid state=$(pid_state "$pid") wchan=$(pid_wchan "$pid"); skipping probe"
			sleep_for="$CHECK_INTERVAL"
			if [ "$restore_done" -eq 0 ] && [ "$elapsed" -lt 5 ]; then
				sleep_for=$((5 - elapsed))
				[ "$sleep_for" -lt 1 ] && sleep_for=1
			fi
			sleep "$sleep_for"
			continue
		fi

		if [ "$launch_at" -gt 0 ] && [ "$now" -ge "$boot_until" ]; then
			log_line "SARndbox pid $pid survived BOOT_GRACE"
			consecutive_launch_fails=0
			launch_at=0
			boot_until=0
		fi

		if [ "$first_start" -eq 1 ] && [ "$APP_LOG_KNOWN" -eq 0 ]; then
			log_line "using fallback checks for adopted pid $pid: process existence plus /proc state/wchan only"
			first_start=0
		fi

		if [ "$APP_LOG_KNOWN" -eq 1 ]; then
			run_primary_probe
		else
			run_fallback_probe "$pid"
		fi
		write_state "$pid"

		if [ "$LAST_PROBE_RESULT" = "ok" ]; then
			if [ "$APP_LOG_KNOWN" -eq 1 ] && check_kinect_health; then
				log_line "KINECT STREAM FAILING: $KINECT_ERR_NEW new USB transfer errors in one cycle (threshold $KINECT_ERR_THRESHOLD)"
				log_postmortem "$pid"
				restart_path "kinect stream failure"
				launch_at="$(date +%s)"
				boot_until=$((launch_at + BOOT_GRACE))
				restore_done=0
				KINECT_ERR_SEEN=0
				continue
			fi
			consecutive_probe_fails=0
			log_line "probe ok: $LAST_PROBE_DETAIL"
			sleep "$CHECK_INTERVAL"
			continue
		fi

		consecutive_probe_fails=$((consecutive_probe_fails + 1))
		log_line "probe failed (${consecutive_probe_fails}/${PROBE_FAILS_BEFORE_RESTART}): $LAST_PROBE_DETAIL"
		if [ "$consecutive_probe_fails" -lt "$PROBE_FAILS_BEFORE_RESTART" ]; then
			sleep 1
			continue
		fi

		log_line "frozen SARndbox suspected after $consecutive_probe_fails consecutive probe failures"
		log_postmortem "$pid"
		terminate_sarndbox_and_keepalive
		consecutive_probe_fails=0
		restart_path "probe failures"
		launch_at="$(date +%s)"
		boot_until=$((launch_at + BOOT_GRACE))
		restore_done=0
		sleep 1
	done
}

while [ "$#" -gt 0 ]; do
	case "$1" in
		--dry-run)
			DRY_RUN=1
			;;
		--status)
			STATUS_ONLY=1
			;;
		-h|--help)
			usage
			exit 0
			;;
		*)
			usage >&2
			exit 2
			;;
	esac
	shift
done

cd "$REPO_ROOT" || exit 1

if [ "$DRY_RUN" -eq 1 ] && [ "$STATUS_ONLY" -eq 1 ]; then
	usage >&2
	exit 2
fi

if [ "$STATUS_ONLY" -eq 1 ]; then
	print_status
	exit 0
fi

if [ "$DRY_RUN" -eq 1 ]; then
	one_cycle_dry_run
	exit 0
fi

main_loop
