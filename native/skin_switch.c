/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "skin_switch.h"
#include "firmware.h"
#include "dm41.h"
#include "face.h"
#include "overlay.h"
#include "paper_render.h"
#include <stdio.h>
#include <string.h>
bool np_select_skin(np_app *current, const char *kml, char *error, size_t size) {
  np_app *candidate = NULL;
  np_skin_info info;
  const char *failure = NULL;
  if (error && size) error[0] = 0;
  if (!current) { failure = "Open a calculator first."; goto fail; }
  if (current->pressed != NP_NO_KEY) {
    failure = "Release the calculator key before selecting a skin."; goto fail;
  }
  if (!np_skin_preflight(kml, &info, error, size)) return false;
  if (!current->kml->model || strcmp(info.model, current->kml->model)) {
    failure = "The selected skin belongs to a different calculator model."; goto fail;
  }
  /* The skin may come without the ROM beside it (an old Nonpareil or upstream
     skin, 0.16): it then runs this calculator's ROM. */
  candidate = np_open_skin_candidate(kml, current->ncd);
  if (!candidate) { failure = np_open_error(); goto fail; }
  if (!candidate->kml->model || strcmp(candidate->kml->model,current->kml->model)) {
    failure = "The selected skin belongs to a different calculator model."; goto fail;
  }
  /* No fallible operation follows publication. Candidate now owns the old
     artwork for disposal, but retains its own fresh simulator and callbacks.
     Never swap ncd, display, paper, timing or any live-core/peripheral fields. */
  /* The faceplate kept, or being painted ahead on a thread, belongs to the faces handed over
     below and freed with the candidate: stop that paint and empty the slot first (it read the
     freed fonts: a SIGSEGV in np_face_paint_stoppable on Android, where select() reopens the
     model shown with another skin). */
  np_face_kept_drop(current);
  if (current->dm41)
    current->dm41_views = np_dm41_views(current->dm41);
#define SWAP(field) do { unsigned char old[sizeof current->field]; \
  memcpy(old,&current->field,sizeof old); \
  memcpy(&current->field,&candidate->field,sizeof old); \
  memcpy(&candidate->field,old,sizeof old); } while(0)
  SWAP(kml);SWAP(base);SWAP(pixels);SWAP(segments);SWAP(ann);SWAP(segment_masks);SWAP(segment_coverage);
  SWAP(key_press_images);SWAP(key_art);SWAP(switch_images);SWAP(switch_width);SWAP(switch_height);
  SWAP(switch_dx);SWAP(switch_dy);
  SWAP(width);SWAP(height);SWAP(sw);SWAP(sh);SWAP(aw);SWAP(ah);
  SWAP(dm_matrix);SWAP(dm_frame);SWAP(stack_y);SWAP(dm41);SWAP(printer);
  SWAP(skin_digit); /* the bitmap skin's declared digit block */
  SWAP(face); /* adaptive face description (NULL for bitmap skins) */
  SWAP(face_alt); /* its other orientation, if the KML names one */
  SWAP(face_standard); /* which of the two is the model's standard orientation */
  SWAP(keymap_offered); /* keymap_shown is the user's choice across skins */
  SWAP(guise_root);SWAP(guise_face);SWAP(guise_label);SWAP(guise_shown);
  SWAP(guise_shift);SWAP(guise_letters);SWAP(guise_missing);
#undef SWAP
  np_firmware_skin(current, kml);
  current->dm41_key = false;
  if (current->dm41)
    np_dm41_set_views(current->dm41, current->dm41_views);
  np_hp75_screen_sync(current); /* a Large Screen face puts its display on the loop */
  if (!current->printer.back)
    np_paper_motion_reset(current);
  current->dirty = true;
  current->slide.sw = -1; /* the new skin's switches are not being slid */
  /* The new skin was built without magnification or an overlay. Repaint
   * the live view settings in the swapped-in geometry. */
  if (current->magnify_by[0] || current->magnify_by[1] || (current->face && current->overlay) ||
      np_keymap_labels(current))
    np_magnify_refresh(current);   /* the choice of the orientation it shows */
  np_lp_guise_update(current);
  if (!current->overlay)
    np_overlay_modules_changed(current);
  np_close(candidate);
  return true;
fail:
  if (failure && error && size) snprintf(error,size,"%s",failure);
  np_close(candidate);
  return false;
}
