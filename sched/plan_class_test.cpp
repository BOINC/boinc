#include "coproc.h"
#include "sched_config.h"
#include "sched_types.h"
#include "sched_shmem.h"
#include "plan_class_spec.h"

SCHED_SHMEM* ssp = 0;
GUI_URLS gui_urls;
PROJECT_FILES project_files;

SCHEDULER_REQUEST sreq;
SCHEDULER_REPLY sreply;

int main() {
    g_request = &sreq;
    g_reply = &sreply;
    g_wreq = &sreply.wreq;

    PLAN_CLASS_SPECS pcs;
    int retval = pcs.parse_file("plan_class_spec.xml.sample");
    if (retval) {
        printf("parse_file: %d\n", retval);
        exit(1);
    }

    config.debug_version_select = true;

    HOST_USAGE hu;

    strcpy(sreq.host.p_features, "pni");
    sreq.host.p_fpops =5e9;
    g_wreq->effective_ncpus = 4;

    if (0) {
        sreq.coprocs.nvidia.fake(18000, 512*MEGA, 490*MEGA, 1);
        sreq.coprocs.nvidia.opencl_prop.opencl_device_version_int = 0;
        sreq.coprocs.add(sreq.coprocs.nvidia);
    }
    if (0) {
        sreq.coprocs.ati.fake(512*MEGA, 256*MEGA, 1);
        sreq.coprocs.ati.have_cal = true;
        sreq.coprocs.ati.opencl_prop.opencl_device_version_int = 0;
        sreq.coprocs.add(sreq.coprocs.ati);
    }
    if (1) {
        COPROC c;
        fake_opencl(c.opencl_prop, "Mali-T628");
        strcpy(c.type, c.opencl_prop.name);
        sreq.coprocs.add(c);
    }

    for (const PLAN_CLASS_SPEC& spec: pcs.classes) {
        WORKUNIT wu;
        wu.id = 100;
        wu.batch = 100;
        printf("Plan class %s:\n", spec.name);
        bool b = pcs.check(sreq, spec.name, hu, &wu);
        if (b) {
            printf("    check succeeded\n");
            printf("\tgpu_usage: %f\n\tgpu_ram: %fMB\n\tavg_ncpus: %f\n\tprojected_flops: %fG\n\tpeak_flops: %fG\n",
                hu.gpu_usage,
                hu.gpu_ram/1e6,
                hu.avg_ncpus,
                hu.projected_flops/1e9,
                hu.peak_flops/1e9
            );
        } else {
            printf("    check failed\n");
        }
    }
}
