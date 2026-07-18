#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
fix_defense_formation.py

Modify the defense formation file for Plone RoboCup team:
- CB (unum 2,3): cap x at -35 (if x > -35, set to -35)
- SB (unum 4,5): cap x at -35 (if x > -35, set to -35)
- DM (unum 6):   cap x at -28 (if x > -28, set to -28)
- Goalie (1) and offensive players (7-11): unchanged

"Cap at" means: if the player is positioned further forward (x greater than
the threshold), pull them back to the threshold. If already behind, leave them.
"""

import shutil
import os
import sys

FORMATIONS_DIR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                              "data", "formations-dt")
CONF_FILE = os.path.join(FORMATIONS_DIR, "defense-formation.conf")
BACKUP_FILE = CONF_FILE + ".bak3"

# Which unums get which x-cap
CB_SB_UNUMS = {2, 3, 4, 5}   # CenterBack + SideBack
DM_UNUM = 6                    # DefensiveHalf

CB_SB_X_CAP = -35.0
DM_X_CAP = -28.0


def main():
    if not os.path.isfile(CONF_FILE):
        print(f"ERROR: file not found: {CONF_FILE}")
        sys.exit(1)

    # Step 1: backup
    shutil.copy2(CONF_FILE, BACKUP_FILE)
    print(f"Backup saved to: {BACKUP_FILE}")

    # Step 2: read
    with open(CONF_FILE, "r", encoding="utf-8") as f:
        lines = f.readlines()

    # Step 3-4: process sample blocks
    total_samples = 0
    modified_samples = 0
    total_players_capped = 0
    max_displacement = 0.0
    max_displacement_detail = ""

    output_lines = []
    i = 0
    while i < len(lines):
        line = lines[i]
        stripped = line.strip()

        # Detect sample block header: "----- N -----"
        if stripped.startswith("-----") and stripped.endswith("-----"):
            total_samples += 1
            output_lines.append(line)
            i += 1

            # Next line is "Ball X Y"
            if i < len(lines):
                output_lines.append(lines[i])
                i += 1

            # Next 11 lines are player positions: "unum x y"
            sample_modified = False
            for _ in range(11):
                if i >= len(lines):
                    break
                pline = lines[i]
                parts = pline.strip().split()
                if len(parts) >= 3:
                    try:
                        unum = int(parts[0])
                        x = float(parts[1])
                        y = float(parts[2])
                    except ValueError:
                        output_lines.append(pline)
                        i += 1
                        continue

                    new_x = x
                    capped = False

                    if unum in CB_SB_UNUMS and x > CB_SB_X_CAP:
                        new_x = CB_SB_X_CAP
                        capped = True
                    elif unum == DM_UNUM and x > DM_X_CAP:
                        new_x = DM_X_CAP
                        capped = True

                    if capped:
                        displacement = abs(x - new_x)
                        if displacement > max_displacement:
                            max_displacement = displacement
                            max_displacement_detail = (
                                f"sample {total_samples-1}, unum {unum}, "
                                f"x: {x:.2f} -> {new_x:.2f}"
                            )
                        total_players_capped += 1
                        sample_modified = True
                        # Rewrite line with 2 decimal places
                        new_line = f"{unum} {new_x:.2f} {y:.2f}\n"
                        output_lines.append(new_line)
                    else:
                        output_lines.append(pline)
                else:
                    output_lines.append(pline)
                i += 1

            if sample_modified:
                modified_samples += 1
        else:
            output_lines.append(line)
            i += 1

    # Step 6: write back
    with open(CONF_FILE, "w", encoding="utf-8") as f:
        f.writelines(output_lines)
    print(f"Modified file written to: {CONF_FILE}")

    # Step 7: statistics
    print("\n========== STATISTICS ==========")
    print(f"Total samples processed:     {total_samples}")
    print(f"Samples modified:            {modified_samples}")
    print(f"Total player positions capped:{total_players_capped}")
    print(f"Max displacement:            {max_displacement:.2f}")
    if max_displacement_detail:
        print(f"  -> {max_displacement_detail}")
    print("================================")


if __name__ == "__main__":
    main()
