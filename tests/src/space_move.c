//
// Every input combination of space_move_plan_make, followed through to what
// actually moves the window when the scripting addition succeeds or fails.
//
// MOVED_BY_SA stands for "the scripting addition moved it".
// Rows with goldengate set and workaround clear cannot happen on a real Mac
// (the workaround is on for macOS 15 and later); they are kept so the table
// covers every input.
//

#define MOVED_BY_SA -1

// The same two steps as space_manager_move_window_list_to_space.
static inline int space_move_simulate(struct space_move_plan plan, bool sa_ok)
{
    if (plan.try_sa && sa_ok) return MOVED_BY_SA;
    return plan.fallback;
}

// Kept outside TEST_FUNC: commas inside braces would split the macro argument.
static const struct
{
    bool goldengate;
    bool workaround;
    bool has_bridged;
    bool sa_ok;
    bool try_sa;
    int fallback;
    int moved_by;
} space_move_cases[] =
{
    // macOS 27, workaround: scripting addition first, then bridged if exported, else compat id
    { true,  true,  true,  true,  true,  SPACE_MOVE_BRIDGED, MOVED_BY_SA        },
    { true,  true,  true,  false, true,  SPACE_MOVE_BRIDGED, SPACE_MOVE_BRIDGED },
    { true,  true,  false, true,  true,  SPACE_MOVE_COMPAT,  MOVED_BY_SA        },
    { true,  true,  false, false, true,  SPACE_MOVE_COMPAT,  SPACE_MOVE_COMPAT  },

    // macOS 27 without workaround (not reachable): same as older macOS
    { true,  false, true,  true,  false, SPACE_MOVE_BRIDGED, SPACE_MOVE_BRIDGED },
    { true,  false, true,  false, false, SPACE_MOVE_BRIDGED, SPACE_MOVE_BRIDGED },
    { true,  false, false, true,  false, SPACE_MOVE_NATIVE,  SPACE_MOVE_NATIVE  },
    { true,  false, false, false, false, SPACE_MOVE_NATIVE,  SPACE_MOVE_NATIVE  },

    // older macOS, workaround (12.7+, 13.6+, 14.5+, 15, 26)
    { false, true,  true,  true,  false, SPACE_MOVE_BRIDGED, SPACE_MOVE_BRIDGED },
    { false, true,  true,  false, false, SPACE_MOVE_BRIDGED, SPACE_MOVE_BRIDGED },
    { false, true,  false, true,  true,  SPACE_MOVE_COMPAT,  MOVED_BY_SA        },
    { false, true,  false, false, true,  SPACE_MOVE_COMPAT,  SPACE_MOVE_COMPAT  },

    // older macOS without workaround
    { false, false, true,  true,  false, SPACE_MOVE_BRIDGED, SPACE_MOVE_BRIDGED },
    { false, false, true,  false, false, SPACE_MOVE_BRIDGED, SPACE_MOVE_BRIDGED },
    { false, false, false, true,  false, SPACE_MOVE_NATIVE,  SPACE_MOVE_NATIVE  },
    { false, false, false, false, false, SPACE_MOVE_NATIVE,  SPACE_MOVE_NATIVE  },
};

TEST_FUNC(space_move_plan_all_inputs,
{
    for (int i = 0; i < (int)(sizeof(space_move_cases) / sizeof(space_move_cases[0])); ++i) {
        struct space_move_plan plan = space_move_plan_make(space_move_cases[i].goldengate, space_move_cases[i].workaround, space_move_cases[i].has_bridged);

        int moved_by = space_move_simulate(plan, space_move_cases[i].sa_ok);

        if (plan.try_sa != space_move_cases[i].try_sa || (int)plan.fallback != space_move_cases[i].fallback || moved_by != space_move_cases[i].moved_by) {
            printf("                   \e[1;33m%s\e[m\e[1;31m case %d (goldengate=%d workaround=%d bridged=%d sa_ok=%d): try_sa=%d fallback=%d moved_by=%d, expected try_sa=%d fallback=%d moved_by=%d\e[m\n",
                   test_name, i, space_move_cases[i].goldengate, space_move_cases[i].workaround, space_move_cases[i].has_bridged, space_move_cases[i].sa_ok,
                   plan.try_sa, plan.fallback, moved_by,
                   space_move_cases[i].try_sa, space_move_cases[i].fallback, space_move_cases[i].moved_by);
            result = false;
        }
    }
})
