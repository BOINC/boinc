// This file is part of BOINC.
// https://boinc.berkeley.edu
// Copyright (C) 2024 University of California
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

// The "policy" part of task execution is here.
// The "mechanism" part is in app.cpp
//

#include "cpp.h"

#ifdef _WIN32
#include "boinc_win.h"
#else
#include "config.h"
#include <cassert>
#include <csignal>
#endif

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>
#include <fmt/format.h>

using std::vector;
using std::string;
using nlohmann::json;
using fmt::format;

#include "client_types.h"
#include "error_numbers.h"
#include "filesys.h"
#include "md5_file.h"
#include "shmem.h"
#include "util.h"
#include "url.h"
#include "client_msgs.h"
#include "client_state.h"
#include "file_names.h"
#include "log_flags.h"
#include "project.h"
#include "result.h"

// Clean up after finished apps.
// Called every second from the main polling loop.
//
bool CLIENT_STATE::handle_finished_apps() {
    ACTIVE_TASK* atp;
    bool action = false;
    static double last_time = 0;
    if (!clock_change && now - last_time < HANDLE_FINISHED_APPS_PERIOD) return false;
    last_time = now;

    vector<ACTIVE_TASK*>::iterator iter;

    iter = active_tasks.active_tasks.begin();
    while (iter != active_tasks.active_tasks.end()) {
        atp = *iter;
        switch (atp->task_state()) {
        case PROCESS_EXITED:
        case PROCESS_WAS_SIGNALED:
        case PROCESS_EXIT_UNKNOWN:
        case PROCESS_COULDNT_START:
        case PROCESS_ABORTED:
            if (log_flags.task) {
                msg_printf(atp->wup->project, MSG_INFO,
                    "Computation for task %s finished", atp->result->name
                );
            }
            app_finished(*atp);
            if (!action) {
                adjust_rec();     // update REC before erasing ACTIVE_TASK
            }
            iter = active_tasks.active_tasks.erase(iter);
            delete atp;
            set_client_state_dirty("handle_finished_apps");

            // the following is critical; otherwise the result is
            // still in the "scheduled" list and enforce_schedule()
            // will try to run it again.
            //
            request_schedule_cpus("handle_finished_apps");
            action = true;
            break;
        default:
            ++iter;
        }
    }
    return action;
}

// Handle a task that has finished.
// Mark its output files as present, and delete scratch files.
// Don't delete input files because they might be shared with other WUs.
// Update state of result record.
//
int CLIENT_STATE::app_finished(ACTIVE_TASK& at) {
    RESULT* rp = at.result;
    bool had_error = false;

#ifndef SIM
    FILE_INFO* fip;
    char path[MAXPATHLEN];
    int retval;
    double size;

    // scan the output files, check if missing or too big.
    // Don't bother doing this if result was aborted via GUI or by project
    //
    switch (rp->exit_status) {
    case EXIT_ABORTED_VIA_GUI:
    case EXIT_ABORTED_BY_PROJECT:
        break;
    default:
        for (const FILE_REF& fref: rp->output_files) {
            fip = fref.file_info;
            if (fip->uploaded) continue;
            get_pathname(fip, path, sizeof(path));
            retval = file_size(path, size);
            if (retval) {
                if (fref.optional) {
                    fip->upload_urls.clear();
                    continue;
                }

                // an output file is unexpectedly absent.
                //
                fip->status = retval;
                had_error = true;
                msg_printf(
                    rp->project, MSG_INFO,
                    "Output file %s for task %s absent",
                    fip->name, rp->name
                );
            } else if (size > fip->max_nbytes) {
                // Note: this is only checked when the application finishes.
                // The total disk space is checked while the application is running.
                //
                msg_printf(
                    rp->project, MSG_INFO,
                    "Output file %s for task %s exceeds size limit.",
                    fip->name, rp->name
                );
                msg_printf(
                    rp->project, MSG_INFO,
                    "File size: %f bytes.  Limit: %f bytes",
                    size, fip->max_nbytes
                );

                fip->delete_file();
                fip->status = ERR_FILE_TOO_BIG;
                had_error = true;
            } else {
                if (!fip->uploadable() && !fip->sticky) {
                    fip->delete_file();     // sets status to NOT_PRESENT
                } else {
                    retval = 0;
                    if (fip->gzip_when_done) {
                        retval = fip->gzip();
                    }
                    if (!retval) {
                        retval = md5_file(path, fip->md5_cksum, fip->nbytes);
                    }
                    if (retval) {
                        fip->status = retval;
                        had_error = true;
                    } else {
                        fip->status = FILE_PRESENT;
                    }
                }
            }
        }
    }
#endif

    if (rp->exit_status != 0) {
        had_error = true;
    }

    if (had_error) {
        switch (rp->exit_status) {
        case EXIT_ABORTED_VIA_GUI:
        case EXIT_ABORTED_BY_PROJECT:
        case EXIT_OVERDUE_EXCEEDED:
            rp->set_state(RESULT_ABORTED, "CS::app_finished");
            break;
        default:
            rp->set_state(RESULT_COMPUTE_ERROR, "CS::app_finished");
        }
        rp->project->njobs_error++;
    } else {
#ifdef SIM
        rp->set_state(RESULT_FILES_UPLOADED, "CS::app_finished");
        rp->set_ready_to_report();
        rp->completed_time = now;
#else
        rp->set_state(RESULT_FILES_UPLOADING, "CS::app_finished");
        rp->append_log_record();
#endif
        rp->project->update_duration_correction_factor(&at);
        rp->project->njobs_success++;
    }

    double elapsed_time = now - rec_interval_start;
    work_fetch.accumulate_inst_sec(&at, elapsed_time);

    rp->project->pwf.request_if_idle_and_uploading = true;
        // set this to allow work fetch if idle instance,
        // even before upload finishes

    return 0;
}

// Check whether the input and app version files for a result are
// marked as FILE_PRESENT.
// If check_size is set, also check whether they exist and have the right size.
// (Side-effect: files with a size mismatch will be deleted.)
// Side effect: files with size mismatch are deleted.
//
// If fipp is nonzero, return a pointer to offending FILE_INFO on error
//
// Called from:
// CLIENT_STATE::update_results (with check_size=false)
//      to transition result from DOWNLOADING to DOWNLOADED.
// ACTIVE_TASK::start() (with check_size=true)
//      to check files before running a task
//
int CLIENT_STATE::task_files_present(
    RESULT* rp, bool check_size, FILE_INFO** fipp
) {
    WORKUNIT* wup = rp->wup;
    FILE_INFO* fip;
    APP_VERSION* avp = rp->avp;
    int retval, ret = 0;
    if (fipp) *fipp = 0;

    if (!avp->ready) {
        return ERR_FILE_MISSING;
    }

    for (const FILE_REF &fref: wup->input_files) {
        if (fref.optional) continue;
        fip = fref.file_info;
        if (fip->status != FILE_PRESENT) {
            if (fipp) *fipp = fip;
            ret = ERR_FILE_MISSING;
        } else if (check_size) {
            retval = fip->check_size();
            if (retval) {
                if (fipp) *fipp = fip;
                ret = retval;
            }
        }
    }
    return ret;
}

// see if the app version's files have finished downloading,
// and check their signatures.
// If the app version is manifested, validate the manifest.
// If invalid, caller must delete the app version
//
int APP_VERSION::check_ready() {
    for (const FILE_REF &fref: app_files) {
        FILE_INFO *fip = fref.file_info;
        if (fip->status == FILE_PRESENT) {
            if (!cc_config.unsigned_apps_ok) {
                int retval = fip->check_signature();
                if (retval) return retval;
            }
        } else {
            return ERR_FILE_MISSING;
        }
    }
    if (manifested()) {
        string s = matches_manifest();
        if (!s.empty()) {
            msg_printf(project, MSG_INTERNAL_ERROR,
                "manifest invalid: %s", s.c_str()
            );
            return ERR_MANIFEST_INVALID;
        }
    }
    return 0;
}

// see if non-ready app versions are now ready.
//
bool CLIENT_STATE::check_app_versions() {
    bool change = false;
    auto avi = app_versions.begin();
    while (avi != app_versions.end()) {
        APP_VERSION *avp = *avi;
        if (avp->ready) {
            ++avi;
            continue;
        }
        switch (avp->check_ready()) {
        case 0:
            avp->ready = true;
            change = true;
            break;
        case ERR_MANIFEST_INVALID:
            delete_results(avp);
            delete avp;
            avi = app_versions.erase(avi);
            change = true;
            continue;
        default:
            break;
        }
        ++avi;
    }
    return change;
}

int CLIENT_STATE::delete_results(APP_VERSION *avp) {
    auto ri = results.begin();
    while (ri != results.end()) {
        RESULT* rp = *ri;
        if (rp->avp == avp) {
            delete_active_tasks(rp);
            results.erase(ri);
            delete rp;
        } else {
            ++ri;
        }
    }
    return 0;
}

// delete any active tasks that refer to the result
// (there shouldn't be any, but may as well be sure)
//
int CLIENT_STATE::delete_active_tasks(RESULT *rp) {
    auto ati = active_tasks.active_tasks.begin();
    while (ati != active_tasks.active_tasks.end()) {
        ACTIVE_TASK *atp = *ati;
        if (atp->result == rp) {
            atp->abort_task(ERR_MANIFEST_INVALID, "manifest invalid");
            ati = active_tasks.active_tasks.erase(ati);
            delete atp;
        } else {
            ++ati;
        }
    }
    return 0;
}

// The app for the given result failed to start.
// Verify the app version files; maybe one of them was corrupted.
//
int CLIENT_STATE::verify_app_version_files(RESULT* rp) {
    int ret = 0;
    FILE_INFO* fip;
    PROJECT* project = rp->project;

    if (project->anonymous_platform) return 0;
    APP_VERSION* avp = rp->avp;
    for (FILE_REF &fref: avp->app_files) {
        fip = fref.file_info;
        int retval = fip->verify_file(true, true, false);
        if (retval && log_flags.task_debug) {
            msg_printf(fip->project, MSG_INFO,
                "app version file %s: bad contents",
                fip->name
            );
            ret = retval;
        }
    }
    return ret;
}

inline double force_fraction(double f) {
    if (f < 0) return 0;
    if (f > 1) return 1;
    return f;
}

double CLIENT_STATE::get_fraction_done(RESULT* result) {
    ACTIVE_TASK* atp = active_tasks.lookup_result(result);
    return atp ? force_fraction(atp->fraction_done) : 0.0;
}

// Find latest version of app for given platform
// or -1 if can't find one
//
int CLIENT_STATE::latest_version(APP* app, char* platform) {
    int best = -1;

    for (APP_VERSION* avp: app_versions) {
        if (avp->app != app) continue;
        if (strcmp(platform, avp->platform)) continue;
        if (avp->version_num < best) continue;
        best = avp->version_num;
    }
    return best;
}

// Find the ACTIVE_TASK in the current set with the matching PID
//
ACTIVE_TASK* ACTIVE_TASK_SET::lookup_pid(int pid) {
    for (ACTIVE_TASK *atp: active_tasks) {
        if (atp->pid == pid) return atp;
    }
    return NULL;
}

// Find the ACTIVE_TASK in the current set with the matching result
//
ACTIVE_TASK* ACTIVE_TASK_SET::lookup_result(RESULT* result) {
    for (ACTIVE_TASK *atp: active_tasks) {
        if (atp->result == result) {
            return atp;
        }
    }
    return NULL;
}

ACTIVE_TASK* ACTIVE_TASK_SET::lookup_slot(int slot) {
    for (ACTIVE_TASK *atp: active_tasks) {
        if (atp->slot == slot) {
            return atp;
        }
    }
    return NULL;
}

#ifndef SIM
// on startup, see if any active tasks have a finished file
// i.e. they finished as the client was shutting down
//
void ACTIVE_TASK_SET::check_for_finished_jobs() {
    for (ACTIVE_TASK *atp: active_tasks) {
        int exit_code;
        if (atp->finish_file_present(exit_code)) {
            msg_printf(atp->wup->project, MSG_INFO,
                "Found finish file for %s; exit code %d",
                atp->result->name, exit_code
            );
#ifdef _WIN32
            atp->handle_exited_app(exit_code);
#else
            // The finish file contains an exit code, not a waitpid() status.
            //
            atp->handle_exited_app(exit_code, true);
#endif
        }
    }
}
#endif

// check for overdue results once/day
// called at startup and once/sec after
//
void CLIENT_STATE::check_overdue() {
    static double t = 0;
    if (now < t) return;
    active_tasks.report_overdue();
    t = now + 86400;
}

////////////// DOCKER CLEANUP ///////////////////

// lists of image and container names for active jobs
//
struct DOCKER_JOB_INFO {
    vector<string> images;
    vector<string> containers;
    bool image_present(string name) {
        return std::find(images.begin(), images.end(), name) != images.end();
    }
    bool container_present(string name) {
        return std::find(containers.begin(), containers.end(), name) != containers.end();
    }
};

// clean up a Podman installation
// (Unix: the host; Win: a WSL distro)
//
void cleanup_docker(DOCKER_JOB_INFO &info, DOCKER_CONN &dc) {
    int retval;
    vector<string> out, out2;
    char cmd[1024];
    string name;

    // debug
    // dc.verbose = true;
    // dc.command("system info; printenv", out);

    // first containers
    //
    retval = dc.command("ps --all", out, false);
    if (retval) {
        fprintf(stderr, "%s command failed: ps --all\n",
            docker_type_str(dc.type)
        );
    } else {
        for (string line: out) {
            retval = dc.parse_container_name(line, name);
            if (retval) continue;
            if (!docker_is_boinc_name(name.c_str())) continue;
            if (info.container_present(name)) continue;
            sprintf(cmd, "rm -f %s", name.c_str());
            retval = dc.command(cmd, out2, true);
            if (retval) {
                fprintf(stderr, "%s command failed: %s\n",
                    docker_type_str(dc.type), cmd
                );
                continue;
            }
            msg_printf(NULL, MSG_INFO,
                "Removed unused %s container: %s",
                docker_type_str(dc.type), name.c_str()
            );
        }
    }

    // then images
    //
    retval = dc.command("images", out, false);
    if (retval) {
        fprintf(stderr, "%s command failed: images\n",
            docker_type_str(dc.type)
        );
    } else {
        for (string line: out) {
            retval = dc.parse_image_name(line, name);
            if (retval) continue;
            if (!docker_is_boinc_name(name.c_str())) continue;
            if (info.image_present(name)) continue;
            sprintf(cmd, "image rm %s", name.c_str());
            retval = dc.command(cmd, out2, true);
            if (retval) {
                fprintf(stderr, "%s command failed: %s\n",
                    docker_type_str(dc.type), cmd
                );
                continue;
            }
            msg_printf(NULL, MSG_INFO,
                "Removed unused %s image: %s",
                docker_type_str(dc.type), name.c_str()
            );
        }
    }
}

// remove old BOINC images and containers from Podman installations
//
void CLIENT_STATE::docker_cleanup() {
    // make lists of the images and containers used by active jobs
    //
    DOCKER_JOB_INFO info;
    for (ACTIVE_TASK *atp: active_tasks.active_tasks) {
        if (!strstr(atp->app_version->plan_class, "docker")) continue;
        char buf[256];
        escape_project_url(atp->wup->project->master_url, buf);
        string s = docker_image_name(buf, atp->wup->name);
        info.images.push_back(s);
        s = docker_container_name(buf, atp->result->name);
        info.containers.push_back(s);
    }

    // go through local Podman installations and remove
    // BOINC images and containers not in the above lists
    //
#ifdef _WIN32
    if (host_info.use_wslc) {
        DOCKER_CONN dc;
        dc.init_wslc();
        cleanup_docker(info, dc);
    } else {
        for (WSL_DISTRO &wd: host_info.wsl_distros.distros) {
            if (wd.docker_version.empty()) continue;
            DOCKER_CONN dc;
            dc.init(wd);
            cleanup_docker(info, dc);
        }
    }
#else
    if (strlen(host_info.docker_version)) {
        DOCKER_CONN dc;
        dc.init(host_info.docker_type);
        cleanup_docker(info, dc);
    }
#endif
}

// f is a file entry in the app version's manifest.
// Make sure it matches a file ref in the app version
//
string file_matches_manifest(json &f, APP_VERSION &av) {
    string pname = f["physical_name"].get<string>();
    for (FILE_REF& fref : av.app_files) {
        FILE_INFO &fi = *fref.file_info;
        if (fi.name == pname) {
            if (f["logical_name"].is_null()) {
                if (strlen(fref.open_name)) {
                    return "logical name not empty";
                }
            } else {
                if (fref.open_name != f["logical_name"].get<string>()) {
                    return "logical name mismatch";
                }
            }
            if (fi.file_signature != f["signature"].get<string>()) {
                return "signature";
            }
            json urls = f["urls"];
            size_t n = urls.size();
            if (n != fi.download_urls.urls.size()) {
                return "number of URLs";
            }
            for (size_t i=0; i<n; i++) {
                if (fi.download_urls.urls[i] != urls.at(i).get<string>()) {
                    return "url";
                }
            }
            if (fref.copy_file != f["copy_file"].get<bool>()) {
                return "copy_file";
            }
            if (fi.executable != f["executable"].get<bool>()) {
                return "executable";
            }
            if (fref.main_program != f["main_program"].get<bool>()) {
                return "main_program";
            }
            if (fi.download_gzipped != f["gzip"].get<bool>()) {
                return "gzip";
            }
            return "";
        }
    }
    return format("no file ref for {}", pname);
}

string APP_VERSION::matches_manifest() {
    string path = "";
    for (const FILE_REF& fref: app_files) {
        if (!strcmp(fref.open_name, MANIFEST_FILENAME)) {
            path = format("{}/{}", project->project_dir(), fref.file_info->name);
            break;
        }
    }
    if (path.empty()) {
        msg_printf(project, MSG_INTERNAL_ERROR, "no manifest file");
        return "no manifest file";
    }

    json m;
    try {
        m = json::parse(std::ifstream(path));
    }
    catch (...) {
        return "JSON parse error";
    }

    size_t nfiles = 1;      // for the manifest file itself
    try {
        if (m["type"].get<string>() != "app version manifest") {
            return "type";
        }
        if (m["app_name"].get<string>() != app->name) {
            return "app_name";
        }
        if (m["version_num"].get<int>() != version_num) {
            return "version_num";
        }
        if (m["platform"].get<string>() != platform) {
            return "platform";
        }
        if (m["plan_class"].get<string>() != plan_class) {
            return "plan_class";
        }
        if (m["file_prefix"].get<string>() != file_prefix) {
            return "file_prefix";
        }
        if (m["api_version"].get<string>() != api_version) {
            return "api_version";
        }
        if (m["dont_throttle"].get<bool>() != dont_throttle) {
            return "dont_throttle";
        }
        if (m["needs_network"].get<bool>() != needs_network) {
            return "needs_network";
        }
        if (m["is_wrapper"].get<bool>() != is_wrapper) {
            return "is_wrapper";
        }
        for (auto f: m["files"]) {
            string s = file_matches_manifest(f, *this);
            if (!s.empty()) {
                return s;
            }
            nfiles++;
        }
    }
    catch (...) {
        return "JSON field missing";
    }

    if (nfiles != app_files.size()) {
        return "wrong nfiles";
    }
    return "";
}
