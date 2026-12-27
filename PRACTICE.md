# Practice guide

The library shows the characters, stage, and player names when the replay includes them. Type your opponent’s name in **Find** to see your games against them. If a player has only a Slippi connect code, the library shows that instead. The library remembers your last selection. For first-time setup, see the [README](README.md).

## Open a full replay

Choose **Open replay…** in the library, press **⌘O** on Mac or **Ctrl+O** on Windows, and select a two-player singles `.slp` file. On Mac you can also use Finder’s **Open With → Melee Training Lab**. The whole match opens on the timeline, including games where neither player pressed a bookmark button.

Scrub to any frame and press **Play**. Both fighters follow the replay until you give the selected fighter an input. You can switch fighters, step through frames or retry right there. If you find a spot you want to keep, click **Mark moment**. It adds a situation with that frame as its bookmark. Opened matches are available under **Opened replays** in the library.

## Share a situation

Save any input edits you want to keep. Right-click a situation or variation and choose **Share situation…**, or use the **Library** menu. Send the single `.mtlab` file to your friend. They can double-click it or use **Open replay…** in Training Lab. Each import creates an independent copy that opens on the variation you chose.

Sharing a situation includes its original, all its saved variations, both fighters’ recordings, trims, notes, practice settings and recording slots. Sharing an opened match also includes every **Mark moment** you saved on that match. To send just one of those situations, share its library row instead.

Even a short clip contains the whole playable recording and, when available, the original SLP. Your friend can see both players’ names and connect codes and read the included notes. Your folders, hidden marks, local paths and game disc stay on your computer. Your friend needs their own copy of Melee.

## Mark a situation in a match

Press **D-pad ↓** once while playing a match in Slippi. When the trainer scans that replay, the press becomes a bookmark. To change the shortcut, open **Library → Bookmark buttons…**, pick one to three presses, and choose **Save and scan**. Press them in order within one second. Repeated buttons need separate taps. The final press marks the frame. For example, choose **D-pad Down** three times for a triple tap. This setting applies to matches in all your replay folders. In the trainer itself, **D-pad ↓** retries the open situation.

## Play a situation

Select a situation to open its game, timeline, fighters and notes together. A new situation opens paused at its clip start. By default that is six seconds before your bookmark, with the preceding 30 seconds prepared for scrubbing. Returning to a saved attempt restores its position and recorded inputs.

The first participating fighter is selected by default. Press **Play**, **Space** with the player focused, or **Start** on the GameCube controller. Leave the controller neutral to watch both fighters follow the recording. Your first gameplay input replaces the selected fighter’s entire controller on that frame. Releasing everything gives you neutral. The other fighter continues their recording. Select the other fighter beside the game to play their side at the current position. A GameCube controller in any socket on the Wii U adapter can control either fighter.

Freeze or step to a frame and click **Set start here** below the timeline to make it the retry point. **Set end here** sets the last frame. Both controls keep the current playhead in place. You can also scrub and drag either edge of the highlighted clip. **Full game** expands the timeline beyond the clip. Select a handle or the playhead and use the keyboard arrows for one frame, or Shift+arrow for one second. Trims save per situation. A full match stops on its last frame. A marked or trimmed clip loops back to its start until you take control. Once you take control, your attempt can continue past that end.

To take over in the middle of a move, freeze the game, select **Play Marth** (or your fighter), then open **Replay inputs** below the game and uncheck that fighter. Press **Play** or advance one frame. From the next frame, your fighter uses your controller, including neutral, while the other fighter keeps following their recording. You can turn either recording off independently. An unchecked fighter you aren’t controlling receives neutral inputs. Check a fighter again to resume their recorded inputs. **Save as new variation…** keeps a separate recording of the inputs you played.

In a marked situation the timeline uses the bookmarked frame as zero. A full replay uses match time. Adjust playback speed with the rate menu beside Play. **Retry** and **D-pad ↓** return to the retry point and keep each fighter’s **Replay inputs** setting. With **Play Marth** selected and Marth’s recording unchecked, you control him from the first frame after that point. The timeline, fighter selection, transport and recording tools all operate on the same game.

Switch between **Situations** and **Practice tools** in the right sidebar. Drag the divider to adjust the sidebar width. A situation has no title until you give it one under **Situation title**, below the library. Titled situations stand out in bold in the list. The rest show the players and fighters. Clear the field to remove a title. With a variation selected, **Variation title** renames just that variation. Keep your analysis in **Notes**. Both fields save automatically and you can search either one.

Select a library row and press **F2** to edit its title. Right-click a row or use **Organize** to create a folder or move the situation and its variations together. In **All folders**, the folder appears on each filed row and a checkmark in the folder menu shows the selected row’s folder. You can search by folder name. To rename or delete a folder, select it in the folder filter and open **Organize**. Deleting a folder returns its situations to **Unfiled**.

Marked a moment by accident? Right-click the bookmark and choose **Hide bookmark**. To bring it back, switch **All situations** to **Hidden**, right-click the row and choose **Restore bookmark**. Hiding a bookmark also hides its variations. Everything stays saved and the SLP is untouched.

Choose **Titled** or **Untitled** to see just those situations. Drills have their own filter. Choose **Has variations** to see one row for each situation with a saved variation. **Saved variations** lists each variation separately. Combine any of these with a folder or a search. **Ctrl+F** focuses search and **Escape** clears the library filters.

Manage the locations searched for SLP files under **Library → Replay folders…**. If a folder moves, click **Locate missing replay folder…** in the library sidebar, select the missing entry, choose **Locate…**, and pick its new folder. **Save and scan** remembers the location on this PC and reconnects matching replays to their existing situations and variations.

## Inspect and edit frames

- Press **Start** or **Pause** to freeze the game on the current frame. **Start** or **Play** resumes it. There is no separate Melee pause. A **Frame frozen** indicator stays over the game while frozen. Tap **D-pad →** to advance one frame or **←** to go back one. Holding either direction repeats and accelerates up to normal playback speed. Releasing it leaves the game on that frame. The keyboard’s **←** and **→** do the same when you aren’t typing or using the library. **D-pad ↑** is Melee’s taunt. **↓** retries the clip.
- While paused, check the bottom corners for each fighter’s action and animation frame. **State** counts game frames until the next action change in the current recording. **Hitlag** and **Hitstun** come directly from the game. During hitlag the animation and hitstun clocks can stand still. After you take over, or when the next action is unknown, **Anim** or **Loop** estimates how many active frames remain at the current animation speed. A hit, landing or cancel can cut that short.
- Each fighter’s GameCube controller shows the inputs used for the displayed frame. A button lights up mint on the frame it’s pressed and stays gold while held. The sticks show direction and the shoulder meters show trigger pressure. Under **Practice tools → Game overlays**, toggle **Controllers**, **Fighter states when paused**, and **Hitboxes and hurtboxes** independently. The first two choices carry over to your next session.
- Under **Practice tools → Edit frame inputs**, click either fighter to pause. This works even with the controllers hidden. Clicking a controller over the game also opens the editor. Switch fighters at the top of the editor. Click a lit button to release it. Click any button to toggle it, drag either stick or trigger meter, or type exact values. Every change updates the frozen frame directly. **Clear frame** neutralizes every input for this fighter. Use **Save changes** on a saved variation or **Save as new variation…** to keep a separate take.
- You can also edit with the Wii U adapter. If the recording holds B, press and release B while frozen to release it on that frame. Moving a stick or squeezing a trigger edits that control. Untouched controls keep their recorded values. **Shift+B** releases B from the keyboard, and the same shortcut works with A, X, Y, Z, L and R.
- To enter a recorded **←**, **→**, **↓**, or **Start** using the controller, hold **D-pad ↓** for 0.6 seconds while frozen, or check **Controller D-pad and Start set inputs** in the editor. Tap the buttons you want to toggle. Hold **↓** again to return to frame stepping. **D-pad ↑** works as a gameplay input in either mode.
- To redo a section, rewind to the first frame you want to replace and choose **Edits → Discard edits from this frame**. To undo the whole current take and land where it began, choose **Edits → Return to first edit and discard**. Step forward to follow Original or the saved variation you opened. Your next controller input starts a new take.

## Practice tools

Pick a tool in the right sidebar. **All tools** takes you back to the list. Choose who to play below the game. **Playback → Prepare before the mark** sets how much of the replay is ready for scrubbing the next time you open a situation.

- **Opponent behavior** lets you play against a saved recording, change how the opponent reacts or record a short loop. Leave the opponent checked under **Replay inputs**.
- **Takeover timing** lets you lock a lead-in or stop one fighter’s recording at an exact frame. For a drill, **Drill loop** takes its place and repeats the drill after a set time.
- **Damage & checkpoints** changes either fighter’s percent for this attempt. **Set checkpoint** remembers the current game state. **Restore** freezes there. In a replay, **Retry** still goes to the clip start. In a drill it goes to your checkpoint. Checkpoints are temporary, so save a variation for anything you want to come back to.
- **Fighter data** shows both fighters’ inputs, actions, hitboxes, shield health and jumps. Pick a skill under **Drill feedback** to see results such as L-cancel timing. **Situation default** scores built-in drills.

### Practice from an exact frame

Select your fighter, pause and scrub to the first frame you want to play. Open **Practice tools → Takeover timing**. Choose **Lock until here, then take over** and press **Retry**. The replay plays the lead-in even if you press buttons. On the selected frame, your controller takes over even if you do nothing.

You can also set the two points independently with **Set here**.

- **Allow input from** sets the blue lock marker. Starting on that frame, your first new gameplay input takes control.
- **End recording at** sets the purple arrow. Your fighter follows the replay until your first input or this frame, whichever comes first. This leaves the recording itself intact.

Use **−1** and **+1** to move a point by one frame. The clip start is already on screen, so the earliest playable frame is the next one. **Clear** removes a point. Each situation remembers its timing. Saving a new variation keeps the inputs you played and leaves its timing open so you can watch it back. Checking your fighter under **Replay inputs** resumes the recording for this attempt. Retry restores your timing.

### Try the same move against different recoveries

Open **Solution**, pick **Play Marth** and go to **Practice tools → Opponent behavior**. Under **Base recording**, check both Falco recordings and press **Retry**. Leave the controller alone to see your saved Marth inputs play against one recovery. Press **D-pad ↓** to draw again. You can also check just one recovery to test it repeatedly.

Each checkbox represents one fighter’s exact inputs across the match. Variation names on the same line share those inputs and count as one choice. The app plays the correct lead-in even when the recordings split before the clip starts. The current recording appears at the top of the panel.

### Decide when the opponent reacts

**Begin changes** controls when the opponent can depart from that recording. **On my first input** waits until you take over. **At clip start** starts on the first tick after the displayed cue. To start later, choose **At selected frame**, scrub to it and click **Use this frame**. Press **Retry** to watch from the beginning. Either timed option works hands-free. **Takeover timing** controls when your own inputs can take over.

Keep **Inputs** on **Keep base inputs** to change only specific reactions. For instance, choose random launch DI and a tech away. The opponent keeps playing their recording until a relevant event. SDI acts during hitlag, DI affects launch or throw release, and a tech attempt times a trigger press for a predicted floor impact. A lockout or a change in trajectory can still make a tech miss. Get-ups follow a missed tech. A response after shieldstun requires the opponent to block first. Choose **Hold shield** to have them shield in advance.

If a hands-free response changes inputs, the game pauses at the clip end so you can save the result. **Save as new variation…** keeps both fighters’ actual inputs, including the random choices that played out. **Save changes** does the same for the variation you’re editing. The saved take plays back without rolling those choices again. Use **Pair recordings…** to keep a specific combination of two saved recordings directly.

### Record a short loop

In **Opponent behavior → Short loops**, pick a fighter and one of six slots for the current situation or variation. **Record now** starts immediately. **Stop & save** keeps the sequence. **Cancel** leaves the previous loop intact. **Clear slot…** removes it.

Under **Play against a loop**, **This slot** repeats the sequence starting at the time chosen under **Behavior**. **Random slot** picks one for each attempt. A weight of 2 makes a loop twice as likely as a weight of 1. Zero skips it. Changes to weights apply to the next draw.

## Manage variations

Original keeps the inputs from the match. Its clip bounds save as soon as you trim them. When you play or edit inputs on Original, use **Save as new variation…** to name and keep that take. You can also use it on an untouched recording to start a separate variation.

On a saved variation, **Save changes** keeps your edits under the same name. **Save as new variation…** keeps a separate take. **Retry** discards unsaved input edits and returns to the clip start using the last saved recording. Saved recordings can include play past the original clip end. Choose the other fighter and save as a new variation to keep a separate response. When you return to its parent, playback uses the parent’s own inputs at the remembered playhead. If you switch situations halfway through an unsaved attempt, it resumes when you return. Variations share one running game. When you switch, the trainer restores the saved playhead or runs forward from the latest frame where both recordings still agree. Both platforms save the recordings and playheads. Windows also saves native game states on disk. On macOS the engine rebuilds the state from the recording after you close the app.

Use **Variation** above the game to select the original, an alternative or a response. Indentation shows which recording a response came from. You can also search by name or use the **Saved variations** library filter.

Open **Manage** above the game to rename, copy or delete what you have open. **Copy to a new situation…** starts a separate situation from the current recording. **Delete variation…** removes the selected recording after confirmation and moves its saved responses up one level.

## Pair fighter recordings

Click **Pair recordings…** above the game, or press Ctrl+Shift+R. Each row is a variation. The two fighter columns show which recording each one uses. Within a column, matching **Original** or **Take** labels mean that the same fighter inputs occur on the same frames. A checkmark identifies the source you chose. An equals sign marks other rows that use the exact same recording for that fighter. Click a variation’s name to play that pairing.

To try a new combination, click one recording in each fighter’s column, check the two source names, enter a variation name, then choose **Save and open**. For the Battlefield Marth–Falco situation, choose Marth from **Solution** and Falco from **What I covered**. To compare, open **Solution** again. Marth’s column shows the same take in both rows, while Falco’s column shows two different recordings. The game simulates each pairing from the situation’s starting state.

The picker uses saved recordings. Save your input edits first to make them available in the picker. A saved pair has its own copy of both fighters’ inputs and stays playable if a source variation is renamed or deleted.

## Check replay accuracy

Open **Debug → Replay accuracy** to investigate a mismatch. The solid dot on the map shows the game and the ring shows the replay. The comparison checks native post-frame results against the corresponding Slippi post-frame samples on both ports. It checks character, action state, position, facing, damage, stocks, animation frame, ground/air state, remaining jumps, shield and hitlag. Discrete fields must agree exactly. Continuous fields have an absolute tolerance of 0.001. The comparison before takeover excludes the frames you played yourself.

The default reconstruction uses the recorded controls, setup, RNG and stage events. Source assistance also applies recorded position, facing and damage before a simulation step when available. The lab shows the number of corrected fighter-frames, remaining measured differences and the result immediately before takeover. Turn off **Use replay corrections** to measure input-only reconstruction. **Apply and reload here** keeps your current frame and unsaved inputs and clears any temporary checkpoint. Older replay versions can lack some measurements. A matching sample covers the measured fields only.

D-pad marks from original replay files remain intact. The local library database, saved situations, recording slots, prepared matches and recent native session diagnostics are under **%LOCALAPPDATA%\MeleeTrainingLab** on Windows and **~/Library/Application Support/MeleeTrainingLab** on macOS. Saved playheads and attempt histories are stored under its **workspace** subfolder.
