#!/bin/bash
# HyprWave Toggle Script

ACTION="$1"
ARG="$2"

CONFIG_FILE="$HOME/.config/hyprwave/config.conf"
LOG_FILE="/tmp/hyprwave-toggle.log"

if [ -z "$ACTION" ]; then
    echo "Usage: hyprwave-toggle {visibility|expand|volume|play|next|prev|set-position|set-theme|set-scale|set-glass}"
    exit 1
fi

# Function to update or insert a key under [General] in config file
update_config() {
    local key="$1"
    local value="$2"

    if [ ! -f "$CONFIG_FILE" ]; then
        echo "Error: Config file not found at $CONFIG_FILE"
        exit 1
    fi

    if grep -q "^$key = " "$CONFIG_FILE"; then
        sed -i "s/^$key = .*/$key = $value/" "$CONFIG_FILE"
    else
        sed -i "/^\[General\]/a $key = $value" "$CONFIG_FILE"
    fi
}

# Function to get hyprwave PID (not this script)
get_hyprwave_pid() {
    pgrep -x hyprwave 2>/dev/null
}

# Handle set-theme (change colors with slide animation)
if [ "$ACTION" = "set-theme" ]; then
    if [ -z "$ARG" ]; then
        echo "Usage: hyprwave-toggle set-theme <theme-name>"
        echo "Available themes:"
        # List from both locations
        if [ -d "$HOME/.local/share/hyprwave/themes" ]; then
            ls -1 "$HOME/.local/share/hyprwave/themes/" 2>/dev/null | sed 's/.css$//' | sed 's/^/   /'
        fi
        if [ -d "/usr/share/hyprwave/themes" ]; then
            ls -1 "/usr/share/hyprwave/themes/" 2>/dev/null | sed 's/.css$//' | sed 's/^/   /'
        fi
        exit 1
    fi
    
    STYLE_FILE="$HOME/.local/share/hyprwave/style.css"
    LAYOUT_FILE_USER="$HOME/.local/share/hyprwave/style-layout.css"
    LAYOUT_FILE_SYSTEM="/usr/share/hyprwave/style-layout.css"
    
    # Check user themes first, then system themes
    THEME_FILE=""
    if [ -f "$HOME/.local/share/hyprwave/themes/$ARG.css" ]; then
        THEME_FILE="$HOME/.local/share/hyprwave/themes/$ARG.css"
    elif [ -f "/usr/share/hyprwave/themes/$ARG.css" ]; then
        THEME_FILE="/usr/share/hyprwave/themes/$ARG.css"
    fi
    
    # Check if theme exists
    if [ -z "$THEME_FILE" ]; then
        echo "❌ Theme not found: $ARG"
        echo ""
        echo "Available themes:"
        echo "  User themes (~/.local/share/hyprwave/themes/):"
        if [ -d "$HOME/.local/share/hyprwave/themes" ]; then
            ls -1 "$HOME/.local/share/hyprwave/themes/" 2>/dev/null | sed 's/.css$//' | sed 's/^/    /'
        else
            echo "    (none - create custom themes here!)"
        fi
        echo ""
        echo "  System themes (/usr/share/hyprwave/themes/):"
        if [ -d "/usr/share/hyprwave/themes" ]; then
            ls -1 "/usr/share/hyprwave/themes/" 2>/dev/null | sed 's/.css$//' | sed 's/^/    /'
        else
            echo "    (none)"
        fi
        exit 1
    fi
    
    # Find layout file (prefer user, fallback to system)
    LAYOUT_FILE=""
    if [ -f "$LAYOUT_FILE_USER" ]; then
        LAYOUT_FILE="$LAYOUT_FILE_USER"
    elif [ -f "$LAYOUT_FILE_SYSTEM" ]; then
        LAYOUT_FILE="$LAYOUT_FILE_SYSTEM"
    else
        echo "❌ Error: style-layout.css not found"
        exit 1
    fi
    
    # Ensure style.css location exists (for AUR users)
    mkdir -p "$HOME/.local/share/hyprwave"
    
    # Check if hyprwave is running
    HYPRWAVE_PID=$(get_hyprwave_pid)
    
    if [ -n "$HYPRWAVE_PID" ]; then
        echo "Changing theme to: $ARG"

        # Concatenate theme + layout into user's style.css and hot-reload live via SIGHUP
        cat "$THEME_FILE" "$LAYOUT_FILE" > "$STYLE_FILE"
        kill -HUP "$HYPRWAVE_PID" 2>/dev/null
        echo "✅ Theme changed to: $ARG (live reload)"
    else
        # Just update theme if not running
        cat "$THEME_FILE" "$LAYOUT_FILE" > "$STYLE_FILE"
        echo "✅ Theme updated. Start hyprwave to see changes."
    fi
    
    exit 0
fi

# Handle set-scale (live reload via SIGHUP, no restart required)
if [ "$ACTION" = "set-scale" ]; then
    if [ -z "$ARG" ]; then
        echo "Usage: hyprwave-toggle set-scale {auto|1|2|3|4}"
        exit 1
    fi

    case "$ARG" in
        auto|1|2|3|4)
            ;;
        *)
            echo "Invalid scale: $ARG"
            echo "Valid values: auto, 1, 2, 3, 4"
            exit 1
            ;;
    esac

    update_config "card_scale" "$ARG"

    HYPRWAVE_PID=$(get_hyprwave_pid)
    if [ -n "$HYPRWAVE_PID" ]; then
        kill -HUP "$HYPRWAVE_PID" 2>/dev/null
        echo "✅ Card scale set to: $ARG (live reload)"
    else
        echo "✅ Card scale set to: $ARG. Start hyprwave to see changes."
    fi
    exit 0
fi

# Handle set-glass (live Liquid Glass toggle or opacity 0.15-0.95 via SIGHUP)
if [ "$ACTION" = "set-glass" ]; then
    if [ -z "$ARG" ]; then
        echo "Usage: hyprwave-toggle set-glass {on|off|0.15..0.95}"
        exit 1
    fi

    GLASS_VAL=""
    GLASS_OPACITY=""
    case "$ARG" in
        on|true)
            GLASS_VAL="true"
            ;;
        off|false)
            GLASS_VAL="false"
            ;;
        *)
            if echo "$ARG" | grep -qE '^0?\.[0-9]+$|^1(\.0+)?$'; then
                GLASS_VAL="true"
                GLASS_OPACITY="$ARG"
            else
                echo "Invalid value: $ARG"
                echo "Valid values: on, off, or an opacity from 0.15 to 0.95 (e.g. 0.65)"
                exit 1
            fi
            ;;
    esac

    update_config "liquid_glass" "$GLASS_VAL"
    if [ -n "$GLASS_OPACITY" ]; then
        update_config "glass_opacity" "$GLASS_OPACITY"
    fi

    HYPRWAVE_PID=$(get_hyprwave_pid)
    if [ -n "$HYPRWAVE_PID" ]; then
        kill -HUP "$HYPRWAVE_PID" 2>/dev/null
        if [ -n "$GLASS_OPACITY" ]; then
            echo "✅ Liquid Glass enabled at opacity $GLASS_OPACITY (live reload)"
        else
            echo "✅ Liquid Glass set to: $GLASS_VAL (live reload)"
        fi
    else
        echo "✅ Liquid Glass updated. Start hyprwave to see changes."
    fi
    exit 0
fi

# Handle set-position (doesn't require hyprwave to be running)
if [ "$ACTION" = "set-position" ]; then
    if [ -z "$ARG" ]; then
        echo "Usage: hyprwave-toggle set-position {left|right|top|bottom}"
        exit 1
    fi
    
    # Validate position
    case "$ARG" in
        left|right|top|bottom)
            ;;
        *)
            echo "Invalid position: $ARG"
            echo "Valid positions: left, right, top, bottom"
            exit 1
            ;;
    esac
    
    # Check if hyprwave is running
    HYPRWAVE_PID=$(get_hyprwave_pid)
    
    if [ -n "$HYPRWAVE_PID" ]; then
        echo "Changing position to: $ARG"
        
        # 1. Hide current instance
        kill -SIGUSR1 "$HYPRWAVE_PID" 2>/dev/null
        
        # 2. Wait for slide-out animation
        sleep 0.4
        
        # 3. Update config
        update_config "edge" "$ARG"
        
        # 4. Kill current instance
        kill -TERM "$HYPRWAVE_PID" 2>/dev/null
        
        # 5. Wait for process to fully exit
        sleep 0.3
        
        # 6. Find hyprwave binary (prefer sibling binary when running from a source dir)
        SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
        HYPRWAVE_BIN=""
        if [ -x "$SCRIPT_DIR/hyprwave" ]; then
            HYPRWAVE_BIN="$SCRIPT_DIR/hyprwave"
        else
            HYPRWAVE_BIN=$(which hyprwave 2>/dev/null)
        fi

        if [ -z "$HYPRWAVE_BIN" ]; then
            if [ -x "$HOME/.local/bin/hyprwave" ]; then
                HYPRWAVE_BIN="$HOME/.local/bin/hyprwave"
            elif [ -x "/usr/bin/hyprwave" ]; then
                HYPRWAVE_BIN="/usr/bin/hyprwave"
            else
                echo "❌ Error: Could not find hyprwave binary"
                echo "   Check that hyprwave is installed"
                exit 1
            fi
        fi

        echo "Using binary: $HYPRWAVE_BIN" > "$LOG_FILE"

        # 7. Restart hyprwave with --start-hidden (detached from caller FDs; keep SIGHUP enabled)
        if [ "$HYPRWAVE_BIN" = "$SCRIPT_DIR/hyprwave" ]; then
            (cd "$SCRIPT_DIR" && exec "$HYPRWAVE_BIN" --start-hidden) </dev/null >> "$LOG_FILE" 2>&1 &
        else
            "$HYPRWAVE_BIN" --start-hidden </dev/null >> "$LOG_FILE" 2>&1 &
        fi
        disown 2>/dev/null || true
        
        # Give it a moment to start
        sleep 0.3
        
        # Verify it started
        if pgrep -x hyprwave > /dev/null; then
            echo "✅ Position changed to: $ARG"
        else
            echo "⚠️  Config updated but hyprwave failed to restart"
            echo "   Check log: $LOG_FILE"
            if [ -f "$LOG_FILE" ]; then
                echo "   Last error:"
                tail -n 5 "$LOG_FILE" | sed 's/^/   /'
            fi
        fi
    else
        # Just update config if not running
        update_config "edge" "$ARG"
        echo "✅ Config updated. Start hyprwave to see changes."
    fi
    
    exit 0
fi

# For all other actions, require hyprwave to be running
HYPRWAVE_PID=$(get_hyprwave_pid)

if [ -z "$HYPRWAVE_PID" ]; then
    echo "HyprWave is not running"
    exit 1
fi

# Handle other actions (send signal to specific PID)
case "$ACTION" in
    visibility)
        kill -SIGUSR1 "$HYPRWAVE_PID"
        ;;
    expand)
        kill -SIGUSR2 "$HYPRWAVE_PID"
        ;;
    play)
        kill -SIGRTMIN "$HYPRWAVE_PID"
        ;;
    next)
        kill -SIGRTMIN+1 "$HYPRWAVE_PID"
        ;;
    prev)
        kill -SIGRTMIN+2 "$HYPRWAVE_PID"
        ;;
    volume)
        kill -SIGRTMIN+3 "$HYPRWAVE_PID"
        ;;
    *)
        echo "Invalid action: $ACTION"
        echo "Usage: hyprwave-toggle {visibility|expand|volume|play|next|prev|set-position|set-theme|set-scale|set-glass}"
        exit 1
        ;;
esac
