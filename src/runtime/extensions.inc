// Name, parameter types (integer, float, bool, string, array), implementation.
EXT(castrelMouseDX, "", cv_int(g.input.dx))
EXT(castrelMouseDY, "", cv_int(g.input.dy))
EXT(castrelTextInput, "", cv_string(c, g.input.text.c_str()))
EXT(castrelCursor, "bb", (g.cursor(a[0].i, a[1].i), cv_void()))
EXT(castrelGamepadReleased, "is", cv_bool(g.input.button(a[0].i, cv_chars(a[1]), Input::Edge::Release)))
