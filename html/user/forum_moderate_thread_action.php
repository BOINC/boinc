<?php
// This file is part of BOINC.
// http://boinc.berkeley.edu
// Copyright (C) 2014 University of California
//
// BOINC is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License
// as published by the Free Software Foundation,
// either version 3 of the License, or (at your option) any later version.
//
// BOINC is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
// See the GNU Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public License
// along with BOINC.  If not, see <http://www.gnu.org/licenses/>.

require_once("../inc/util.inc");
require_once("../inc/forum.inc");
require_once("../inc/forum_email.inc");

check_get_args(array("action", "thread", "tnow", "ttok"));

$logged_in_user = get_logged_in_user();
check_tokens();
BoincForumPrefs::lookup($logged_in_user);
if (DISABLE_FORUMS && !is_admin($logged_in_user)) {
    error_page("Forums are disabled");
}

$action = post_str('action', true);
if (!$action) {
    $action = get_str('action');
}

$thread = BoincThread::lookup_id(get_int('thread'));
if (!$thread) error_page("no thread");
$forum = BoincForum::lookup_id($thread->forum);
if (!$forum) error_page("no forum");

if (!is_moderator($logged_in_user, $forum)) {
    error_page("You are not authorized to moderate this post.");
}

$explanation = "";
$cat = post_int("category", true);
if ($cat) {
    $explanation .= "Reason: ";
    switch ($cat) {
    case 1: $explanation .= "obscene"; break;
    case 2: $explanation .= "flame/hate mail"; break;
    case 3: $explanation .= "commercial spam"; break;
    case 4: $explanation .= "other"; break;
    }
    $explanation .= "\n";
}

$comment = post_str('reason', true);
if ($comment) {
    $explanation .= "Moderator comment: $comment\n";
}

$action_name = '';
switch ($action) {
case "hide":
    $result = hide_thread($thread, $forum);
    if (!$result) error_page('hide failed');
    $action_name = "hidden";
    break;
case "unhide":
    $result = unhide_thread($thread, $forum);
    if (!$result) error_page('unhide failed');
    $action_name = "unhidden";
    break;
case "sticky":
    $result = $thread->update("sticky=1");
    if (!$result) error_page('thread update failed');
    $action_name = "made sticky";
    break;
case "desticky":
    $result = $thread->update("sticky=0");
    if (!$result) error_page('thread update failed');
    $action_name = "made non-sticky";
    break;
case "lock":
    $result = $thread->update("locked=1");
    if (!$result) error_page('thread update failed');
    $action_name = "locked";
    break;
case "unlock":
    $result = $thread->update("locked=0");
    if (!$result) error_page('thread update failed');
    $action_name = "unlocked";
    break;
case "move":
    if ($forum->parent_type != 0) error_page("No");
    $fid = post_int('forumid');
    $new_forum = BoincForum::lookup_id($fid);
    $result = move_thread($thread, $forum, $new_forum);
    if (!$result) error_page('move failed');
    $action_name = "moved from $forum->title to $new_forum->title";
    break;
case "title":
    $new_title = post_str('newtitle');
    $title = BoincDb::escape_string($new_title);
    $result = $thread->update("title='$title'");
    if (!$result) error_page('thread update failed');
    $action_name = "renamed from '$thread->title' to '$new_title'";
    break;
case "delete":
    delete_thread($thread, $forum);
    page_head("Thread deleted");
    echo "Thread successfully deleted.
        <p>
        <a href=forum_forum.php?id=$forum->id>Return to forum</a>
    ";
    page_tail();
    exit;
default:
    error_page("Unknown action");
}

$reason = post_str('reason', true);
if (!$reason) {
    $reason = "None given";
}
ob_start();
$email_success = send_thread_moderation_email(
    $forum, $thread, $reason, $action_name, $explanation
);
$email_output = ob_get_clean();
if ($email_success) {
    header('Location: forum_thread.php?id='.$thread->id);
    exit;
} else {
    page_head(tra("Moderation notice"));
    echo htmlspecialchars($email_output, ENT_QUOTES | ENT_SUBSTITUTE, 'UTF-8');
    echo "<p>".tra("The thread was successfully %1, but the notification email to the thread owner and/or forum moderators failed to send.", htmlspecialchars($action_name, ENT_QUOTES | ENT_SUBSTITUTE, 'UTF-8'))."</p>";
    echo "<a href='forum_thread.php?id=$thread->id'>".tra("Return to thread")."</a>";
    page_tail();
}

?>
