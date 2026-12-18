#ifndef SPACE_MOVE_PLAN_H
#define SPACE_MOVE_PLAN_H

#include <stdbool.h>

enum space_move_method
{
    SPACE_MOVE_BRIDGED,   // SLSPerformAsynchronousBridgedWindowManagementOperation
    SPACE_MOVE_NATIVE,    // SLSMoveWindowsToManagedSpace
    SPACE_MOVE_COMPAT     // SLSSpaceSetCompatID + SLSSetWindowListWorkspace
};

struct space_move_plan
{
    bool try_sa;                      // ask the scripting addition first
    enum space_move_method fallback;  // used if try_sa is false or the scripting addition fails
};

//
// Decides how space_manager_move_window_list_to_space moves windows.
// Kept free of macOS calls so tests/src/space_move.c can check every case.
//
// macOS 27.3 rejects bridged moves from clients, so on macOS 27 the scripting
// addition goes first and the bridged move is only the fallback. Before macOS 27
// the bridged move is used whenever SkyLight exports it. Without it, releases
// that need the space workaround ask the scripting addition before the compat-id
// move, and older releases use the native move.
//
static inline struct space_move_plan space_move_plan_make(bool is_macos_goldengate, bool workaround, bool has_bridged_move)
{
    if (is_macos_goldengate && workaround) {
        return (struct space_move_plan) { true, has_bridged_move ? SPACE_MOVE_BRIDGED : SPACE_MOVE_COMPAT };
    }

    if (has_bridged_move) return (struct space_move_plan) { false, SPACE_MOVE_BRIDGED };
    if (!workaround)      return (struct space_move_plan) { false, SPACE_MOVE_NATIVE  };

    return (struct space_move_plan) { true, SPACE_MOVE_COMPAT };
}

#endif
