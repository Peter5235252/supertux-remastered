// World 3 arrival: Tux and a few Granito reach the tropics, and Tux finds a new
// note from Nolok. Skippable like the other story cutscenes.

function say(text, seconds)
{
  Text.set_text(text);
  Text.fade_in(0.4);
  wait(seconds);
  Text.fade_out(0.4);
  wait(0.3);
}

function initialize()
{
  start_cutscene();

  Tux.deactivate();
  local bonus = Tux.get_bonus();
  Tux.set_bonus("grow");
  Tux.disable_fancy_idling();
  wait(0.05);
  Tux.set_pos(200, 600);
  Tux.set_dir(true);
  GRANITO.set_solid(false);
  GRANITO.enable_gravity(false);
  GRANITO.set_action("right");
  Effect.sixteen_to_nine(0);
  Camera.set_pos(0, 420);
  Effect.fade_in(1.5);

  // The walk in, with a Granito escort.
  Tux.walk(110);
  GRANITO.set_velocity(110, 0);
  Camera.scroll_to(540, 420, 6);
  say(_("After a long trek to the north-east, with a few Granito for company, Tux finally reached the tropics."), 4.5);
  wait(1.2);

  // The Granito cannot go any further.
  Tux.walk(0);
  GRANITO.set_velocity(0, 0);
  GRANITO.set_action("wave-right");
  Tux.set_dir(false);
  say(_("The Granito could take Tux no further. They waved goodbye and wished him luck. Mostly luck."), 4);
  GRANITO.set_action("left");
  GRANITO.set_velocity(-110, 0);
  Tux.set_dir(true);
  Tux.do_jump(-180);
  wait(0.6);

  // Off to the sign.
  Tux.walk(110);
  Camera.scroll_to(1145, 420, 5.6);
  say(_("Tux had barely taken ten steps when he spotted a note, stuck to a sign with a very large thorn."), 4.5);
  wait(1);
  Tux.walk(0);
  Tux.do_jump(-160);
  wait(0.8);

  // The note.
  say(_("\"Tux! Still alive? I am almost impressed.\""), 3.5);
  say(_("\"You beat my yeti. You wrecked my forest. You made friends with rocks. Adorable.\""), 4.5);
  say(_("\"Penny is here, by the way. She is a terrible houseguest. She keeps asking for her fish.\""), 4.5);
  say(_("\"Come and get her, if you dare. The jungle is full of traps, and I am very proud of them. Signed, Nolok.\""), 5);

  Tux.set_dir(false);
  Tux.do_duck();
  wait(0.3);
  Tux.do_standup();
  Tux.set_dir(true);
  LETTER.set_visible(false);
  say(_("Tux read it twice, folded it into a very small square, and tucked it away. For evidence."), 4);
  say(_("Penny was alive, and she was close. That was all Tux needed to know."), 3.5);

  // Off into the jungle.
  Camera.scroll_to(1248, 420, 4);
  Tux.walk(200);
  wait(0.4);
  Tux.do_jump(-420);
  wait(2.5);

  Effect.fade_out(1.5);
  wait(2);
  Tux.set_bonus(bonus);
  end_cutscene();
  stop_music(1);
  wait(1);
  Level.finish(true);
}

function trigger_state(state)
{
  if (state == "start")
    initialize();
}
