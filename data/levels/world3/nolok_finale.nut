// World 3 finale: Tux meets Nolok in person, Nolok makes a hasty exit, Tux
// rescues Penny, and the credits roll. A cutscene, not a boss fight; skippable
// like the other story cutscenes.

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
  Tux.set_pos(120, 600);
  Tux.set_dir(true);
  NOLOK.set_visible(false);
  NOLOK.set_solid(false);
  LETTER.set_visible(false);
  FISH.set_visible(false);
  PENNY.set_action("stand-left");
  Effect.sixteen_to_nine(0);
  Camera.set_pos(0, 420);
  Effect.fade_in(1.5);

  // The trail ends at a cave by the lagoon.
  Tux.walk(130);
  Camera.scroll_to(700, 420, 6.5);
  say(_("The trail of fishcrumbs ended at a cave by the lagoon. This had to be it."), 4);
  wait(1.2);
  Tux.walk(0);
  Tux.do_jump(-160);

  // Nolok steps out.
  play_sound("sounds/evil_nolok_jingle.ogg");
  NOLOK.set_pos(1380, 596);
  NOLOK.set_visible(true);
  NOLOK.set_action("left");
  NOLOK.enable_gravity(false);
  NOLOK.set_velocity(-60, 0);
  wait(1.8);
  NOLOK.set_velocity(0, 0);
  NOLOK.set_action("stand");
  say(_("And there, at long last, stood Nolok. In person. Taller than his letters, and with a lot more cape."), 4.5);

  say(_("\"Tux. You are early. I have not finished gloating.\""), 3.5);
  say(_("\"All that way for one penguin? I never thought you would get past my yeti.\""), 4);
  Tux.set_dir(true);
  Tux.walk(90);
  wait(0.7);
  Tux.walk(0);
  play_sound("speech/tux_murp_01.ogg");
  Tux.kick();
  wait(1.6);
  say(_("\"Hm. Persistent. Fine, you win this round. Enjoy it... we will meet again, Tux!\""), 4);

  // The great escape.
  play_sound("sounds/bigjump.wav");
  NOLOK.set_action("jump");
  NOLOK.set_velocity(280, -380);
  Camera.scroll_to(850, 420, 2);
  wait(1.8);
  NOLOK.set_visible(false);
  LETTER.set_pos(1250, 665);
  LETTER.set_visible(true);
  Tux.do_jump(-300);
  wait(0.6);
  say(_("Nolok was gone. All he left behind was a note."), 3.2);
  say(_("\"P.S. This was a strategic withdrawal, not a retreat. Do not tell anyone I ran. Signed, Nolok.\""), 4.5);
  LETTER.set_visible(false);

  // Penny!
  Camera.scroll_to(1000, 420, 3.5);
  Tux.walk(200);
  wait(3.5);
  Tux.walk(0);
  stop_music(0.5);
  play_music("music/tropical/tropicalbreeze.music");
  PENNY.set_action("stand-left");
  play_sound("speech/penny_runt_01.ogg");
  wait(1.4);
  Tux.do_jump(-420);
  PENNY.set_velocity(0, -300);
  wait(0.9);
  Tux.do_jump(-420);
  say(_("Penny! She was safe, a little grumpy, and absolutely delighted to see him."), 3.5);
  FISH.set_pos(Tux.get_x() + 60, 662);
  FISH.set_visible(true);
  say(_("They still had a picnic to finish. It was three worlds late, but the fish was still good."), 4);

  // The end card.
  Effect.fade_out(2);
  wait(2);
  play_sound("sounds/tada.ogg");
  Text.set_font("big");
  Text.set_anchor_point(4);
  Text.set_anchor_offset(0, 0);
  Text.set_text(_("The End... for now."));
  Text.fade_in(1);
  wait(3);
  Text.fade_out(1);
  wait(1);

  Tux.set_bonus(bonus);
  end_cutscene();
  stop_music(0.5);
  wait(0.6);

  // Roll the credits, then head back to the world map. Level.finish waits until
  // the credits level has handed control back to this level.
  load_level("levels/misc/credits.stl");
  wait(1);
  Level.finish(true);
}

function trigger_state(state)
{
  if (state == "start")
    initialize();
}
