// Mid-world beat: a clearing past the Thorny Thicket, a new note from Nolok,
// and a fish that Tux recognizes. Skippable like the other story cutscenes.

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
  Effect.sixteen_to_nine(0);
  Camera.set_pos(0, 420);
  Effect.fade_in(1.5);

  Tux.walk(120);
  Camera.scroll_to(580, 420, 6.5);
  say(_("Beyond the thicket, the jungle opened into a quiet clearing. Tux had a feeling someone had been here before him."), 5);
  wait(1.2);

  Tux.walk(0);
  Tux.do_jump(-160);
  say(_("Pinned to a sign was a note. Under the note was a fish. A very familiar fish."), 4);

  say(_("\"Still following me? Splendid. I was getting bored.\""), 3.5);
  say(_("\"Past the ruins is a lagoon. Past the lagoon is my hideout. Knock first. Hard. Signed, Nolok.\""), 5);
  LETTER.set_visible(false);

  Tux.walk(70);
  wait(1.6);
  Tux.walk(0);
  say(_("It was the fish from their picnic! Penny must have left it behind on purpose."), 4);
  FISH.set_visible(false);
  Tux.do_jump(-300);
  say(_("A trail of fishcrumbs! Penny was clever, and she was still fighting. Tux tucked the fish under his flipper and hurried on."), 5);

  Camera.scroll_to(1150, 420, 4.5);
  Tux.walk(230);
  wait(0.5);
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
