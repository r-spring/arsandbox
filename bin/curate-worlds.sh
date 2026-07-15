#!/usr/bin/env bash
# curate-worlds.sh — AR-Sandbox world curation tool
#
# Manages which worlds appear in the active rotation (etc/worlds.list).
# The master list of ALL worlds lives in etc/worlds.catalog (never deleted from).
# Playlists live in etc/playlists/*.playlist.
#
# Usage:
#   curate-worlds.sh list
#   curate-worlds.sh active
#   curate-worlds.sh use <nautical|fantasy|all|/path/to/file>
#   curate-worlds.sh set <id> [id...]
#   curate-worlds.sh add <id> [id...]
#   curate-worlds.sh remove <id> [id...]
#   curate-worlds.sh reset
#   curate-worlds.sh --help

# ---------------------------------------------------------------------------
# Paths (all relative to ROOT so the script is portable within the tree)
# ---------------------------------------------------------------------------
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CATALOG="$ROOT/etc/worlds.catalog"
WORLDS_LIST="$ROOT/etc/worlds.list"
WORLDS_LIST_BAK="$ROOT/etc/worlds.list.bak"
WORLDS_LIST_PREV="$ROOT/etc/worlds.list.prev"
PLAYLISTS_DIR="$ROOT/etc/playlists"
STATE_FILE="/tmp/arsandbox-$(basename "$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)")-current-world"

# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

die() { echo "ERROR: $*" >&2; exit 1; }

require_catalog() {
    [ -f "$CATALOG" ] || die "Catalog not found: $CATALOG"
}

# Parse catalog into associative arrays: CATALOG_SCRIPT[id], CATALOG_THEME[id], CATALOG_LABEL[id]
load_catalog() {
    declare -gA CATALOG_SCRIPT CATALOG_THEME CATALOG_LABEL CATALOG_ORDER
    CATALOG_IDS=()
    while IFS='|' read -r id script theme label; do
        # Skip comments and blank lines
        case "$id" in
            ''|\#*) continue ;;
        esac
        CATALOG_IDS+=("$id")
        CATALOG_SCRIPT["$id"]="$script"
        CATALOG_THEME["$id"]="$theme"
        CATALOG_LABEL["$id"]="$label"
    done < "$CATALOG"
}

# Return the script path for an id; sets SCRIPT_OUT; returns 1 if unknown
resolve_id() {
    local id="$1"
    if [ -z "${CATALOG_SCRIPT[$id]+_}" ]; then
        echo "ERROR: Unknown world id '$id' (not in catalog)" >&2
        return 1
    fi
    SCRIPT_OUT="${CATALOG_SCRIPT[$id]}"
    return 0
}

# Validate id exists in catalog AND its script file is present
validate_id() {
    local id="$1"
    resolve_id "$id" || return 1
    local script="${CATALOG_SCRIPT[$id]}"
    if [ ! -f "$script" ]; then
        echo "ERROR: Script file missing for '$id': $script" >&2
        return 1
    fi
    return 0
}

# Read the active worlds.list into array ACTIVE_SCRIPTS (abs paths)
load_active_scripts() {
    ACTIVE_SCRIPTS=()
    if [ -f "$WORLDS_LIST" ]; then
        while IFS= read -r line; do
            [ -z "$line" ] && continue
            case "$line" in \#*) continue ;; esac
            ACTIVE_SCRIPTS+=("$line")
        done < "$WORLDS_LIST"
    fi
}

# Given an array of abs script paths, build reverse-lookup id for display
script_to_id() {
    local script="$1"
    local id
    for id in "${CATALOG_IDS[@]}"; do
        if [ "${CATALOG_SCRIPT[$id]}" = "$script" ]; then
            echo "$id"
            return
        fi
    done
    # Fallback: basename without .sh
    basename "$script" .sh
}

# Backup worlds.list to worlds.list.prev (rolling undo — NOT worlds.list.bak)
backup_prev() {
    if [ -f "$WORLDS_LIST" ]; then
        cp "$WORLDS_LIST" "$WORLDS_LIST_PREV"
    fi
}

# Atomically write new content to worlds.list and reset state index
commit_list() {
    local tmpfile
    tmpfile="$(mktemp "$ROOT/etc/.worlds.list.XXXXXX")"
    cat > "$tmpfile"
    backup_prev
    mv "$tmpfile" "$WORLDS_LIST"
    echo 0 > "$STATE_FILE"
    echo "Active rotation updated. Index reset to world 1."
}

# ---------------------------------------------------------------------------
# Subcommands
# ---------------------------------------------------------------------------

cmd_list() {
    require_catalog
    load_catalog
    load_active_scripts

    # Build a set of active scripts for quick lookup
    declare -A ACTIVE_SET
    local s
    for s in "${ACTIVE_SCRIPTS[@]}"; do
        ACTIVE_SET["$s"]=1
    done

    printf "%-22s %-10s %-16s %s\n" "ID" "THEME" "LABEL" "STATUS"
    printf "%-22s %-10s %-16s %s\n" "--------------------" "--------" "--------------" "------"
    local id
    for id in "${CATALOG_IDS[@]}"; do
        local script="${CATALOG_SCRIPT[$id]}"
        local theme="${CATALOG_THEME[$id]}"
        local label="${CATALOG_LABEL[$id]}"
        local marker="  "
        if [ -n "${ACTIVE_SET[$script]+_}" ]; then
            marker="●"
        fi
        printf "%s %-21s %-10s %s\n" "$marker" "$id" "$theme" "$label"
    done
}

cmd_active() {
    load_active_scripts
    if [ ${#ACTIVE_SCRIPTS[@]} -eq 0 ]; then
        echo "(rotation is empty — run: curate-worlds.sh use nautical)"
        return
    fi
    require_catalog
    load_catalog
    local i
    for i in "${!ACTIVE_SCRIPTS[@]}"; do
        local script="${ACTIVE_SCRIPTS[$i]}"
        local id
        id="$(script_to_id "$script")"
        printf "%2d. %s\n" "$((i+1))" "$id"
    done
}

cmd_use() {
    local target="$1"
    [ -z "$target" ] && die "'use' requires a playlist name or file path"

    require_catalog
    load_catalog

    # Resolve playlist path
    local playlist_file
    if [ -f "$target" ]; then
        playlist_file="$target"
    elif [ -f "$PLAYLISTS_DIR/${target}.playlist" ]; then
        playlist_file="$PLAYLISTS_DIR/${target}.playlist"
    else
        die "Playlist not found: '$target' (tried $PLAYLISTS_DIR/${target}.playlist)"
    fi

    # Read ids from playlist file
    local ids=()
    while IFS= read -r line; do
        [ -z "$line" ] && continue
        case "$line" in \#*) continue ;; esac
        ids+=("$line")
    done < "$playlist_file"

    [ ${#ids[@]} -eq 0 ] && die "Playlist '$playlist_file' contains no world ids"

    # Validate all ids before touching worlds.list
    local id ok=1
    for id in "${ids[@]}"; do
        validate_id "$id" || ok=0
    done
    [ "$ok" -eq 1 ] || exit 1

    # Write
    {
        for id in "${ids[@]}"; do
            echo "${CATALOG_SCRIPT[$id]}"
        done
    } | commit_list

    echo "Rotation set from playlist: $playlist_file (${#ids[@]} worlds)"
}

cmd_set() {
    [ $# -eq 0 ] && die "'set' requires at least one world id"

    require_catalog
    load_catalog

    local ids=("$@")
    local id ok=1
    for id in "${ids[@]}"; do
        validate_id "$id" || ok=0
    done
    [ "$ok" -eq 1 ] || exit 1

    {
        for id in "${ids[@]}"; do
            echo "${CATALOG_SCRIPT[$id]}"
        done
    } | commit_list

    echo "Rotation set to: ${ids[*]}"
}

cmd_add() {
    [ $# -eq 0 ] && die "'add' requires at least one world id"

    require_catalog
    load_catalog
    load_active_scripts

    # Build set of scripts already active
    declare -A ACTIVE_SET
    local s
    for s in "${ACTIVE_SCRIPTS[@]}"; do
        ACTIVE_SET["$s"]=1
    done

    local ids=("$@")
    local id ok=1
    for id in "${ids[@]}"; do
        validate_id "$id" || ok=0
    done
    [ "$ok" -eq 1 ] || exit 1

    local added=()
    local new_scripts=("${ACTIVE_SCRIPTS[@]}")
    for id in "${ids[@]}"; do
        local script="${CATALOG_SCRIPT[$id]}"
        if [ -z "${ACTIVE_SET[$script]+_}" ]; then
            new_scripts+=("$script")
            ACTIVE_SET["$script"]=1
            added+=("$id")
        else
            echo "Note: '$id' is already in the rotation (skipped)"
        fi
    done

    if [ ${#added[@]} -eq 0 ]; then
        echo "Nothing to add — all specified worlds already in rotation."
        return
    fi

    {
        for s in "${new_scripts[@]}"; do
            echo "$s"
        done
    } | commit_list

    echo "Added: ${added[*]}"
}

cmd_remove() {
    [ $# -eq 0 ] && die "'remove' requires at least one world id"

    require_catalog
    load_catalog
    load_active_scripts

    local ids=("$@")
    local id ok=1
    for id in "${ids[@]}"; do
        # Allow removing unknown ids gracefully (they simply can't be in worlds.list)
        if [ -z "${CATALOG_SCRIPT[$id]+_}" ]; then
            echo "ERROR: Unknown world id '$id' (not in catalog)" >&2
            ok=0
        fi
    done
    [ "$ok" -eq 1 ] || exit 1

    # Build set of scripts to remove
    declare -A REMOVE_SET
    for id in "${ids[@]}"; do
        REMOVE_SET["${CATALOG_SCRIPT[$id]}"]=1
    done

    local new_scripts=()
    local s
    for s in "${ACTIVE_SCRIPTS[@]}"; do
        if [ -z "${REMOVE_SET[$s]+_}" ]; then
            new_scripts+=("$s")
        fi
    done

    if [ ${#new_scripts[@]} -eq 0 ]; then
        die "Refusing to write an empty rotation. At least one world must remain."
    fi

    {
        for s in "${new_scripts[@]}"; do
            echo "$s"
        done
    } | commit_list

    echo "Removed: ${ids[*]}"
}

cmd_reset() {
    [ -f "$WORLDS_LIST_BAK" ] || die "No backup found at $WORLDS_LIST_BAK"
    backup_prev
    cp "$WORLDS_LIST_BAK" "$WORLDS_LIST"
    echo 0 > "$STATE_FILE"
    echo "Rotation restored from worlds.list.bak."
    echo "Active worlds:"
    cmd_active
}

usage() {
    cat <<'EOF'
curate-worlds.sh — AR-Sandbox world curation tool

USAGE
  curate-worlds.sh list                        Show all catalog worlds; ● = active
  curate-worlds.sh active                      Show current rotation (numbered)
  curate-worlds.sh use <playlist|file>         Set rotation from a named playlist
                                               (nautical / fantasy / all) or file path
  curate-worlds.sh set <id> [id...]            Set rotation to exactly these ids
  curate-worlds.sh add <id> [id...]            Append ids not already present
  curate-worlds.sh remove <id> [id...]         Drop ids from the rotation
  curate-worlds.sh reset                       Restore rotation from worlds.list.bak
  curate-worlds.sh --help                      Show this help

PLAYLISTS
  etc/playlists/nautical.playlist   6 nautical worlds (shallow→deep descent)
  etc/playlists/fantasy.playlist    5 original fantasy worlds
  etc/playlists/all.playlist        All 13 worlds (Default first)

EXAMPLES
  curate-worlds.sh use nautical
  curate-worlds.sh use all
  curate-worlds.sh set bioluminescence abyss twilight-zone
  curate-worlds.sh add neon
  curate-worlds.sh remove inverted-neon
  curate-worlds.sh reset

NOTES
  - Worlds are never deleted; the catalog is the permanent master list.
  - Every change to worlds.list saves the previous state to worlds.list.prev (undo).
  - worlds.list.bak is ONLY touched by 'reset'.
  - After any change the cycle index resets to world 1.
  - The arcade buttons (next-world.sh / previous-world.sh) cycle whatever is
    in worlds.list, so curation takes effect at the next button press.
EOF
}

# ---------------------------------------------------------------------------
# Dispatch
# ---------------------------------------------------------------------------

SUBCMD="${1:-}"
shift 2>/dev/null || true

case "$SUBCMD" in
    list)    cmd_list ;;
    active)  cmd_active ;;
    use)     cmd_use "$@" ;;
    set)     cmd_set "$@" ;;
    add)     cmd_add "$@" ;;
    remove)  cmd_remove "$@" ;;
    reset)   cmd_reset ;;
    --help|-h|help|"") usage ;;
    *) echo "ERROR: Unknown subcommand '$SUBCMD'" >&2; echo "" >&2; usage >&2; exit 1 ;;
esac
