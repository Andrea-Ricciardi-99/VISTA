# Represents the structured data output by the Vision-Language Model.

# A high-level summary of the current scene state.
string scene_state

# An integer from 0-3 indicating the immediate hazard level.
# 0: Safe
# 1: Caution
# 2: Warning (requires recovery)
# 3: Critical (requires immediate stop)
int32 hazard_level

# True if the primary target is visible in the frame.
bool target_visible

# The bounding box of the target [x1, y1, x2, y2].
# This field is only valid if target_visible is true.
int32[4] target_bbox

# The model's confidence in its assessment, from 0.0 to 1.0.
float32 confidence

# A natural language description of the scene or target.
string description
