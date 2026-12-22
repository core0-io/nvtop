/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "nvtop/extract_gpuinfo.h"
#include "nvtop/time.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static bool snapshot2_test_init(unsigned *count, struct list_head *devices);
static int snapshot2_test_sleep(const struct timespec *delay, struct timespec *remaining);

#define main nvtop_snapshot2_main
#define gpuinfo_init_info_extraction snapshot2_test_init
#define nanosleep snapshot2_test_sleep
#include "../src/nvtop.c"
#include "../src/nvtop_monitor.c"
#include "../src/nvtop_replay.c"
#undef nanosleep
#undef gpuinfo_init_info_extraction
#undef main

#define CHECK(condition)                                                                                               \
  do {                                                                                                                 \
    if (!(condition)) {                                                                                                \
      fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);                                                  \
      return EXIT_FAILURE;                                                                                             \
    }                                                                                                                  \
  } while (0)

// Re-executed with this argument so /proc/self/cmdline holds characters that need escaping
static const char hostile_argument[] = "q\"b\\s\nn\xff";

static const char *test_case;
static unsigned elapsed_ms, starts, stops;
static struct gpu_info test_device;

static bool mode(const char *name) { return strcmp(test_case, name) == 0; }

static int snapshot2_test_sleep(const struct timespec *delay, struct timespec *remaining) {
  (void)remaining;
  elapsed_ms += delay->tv_sec * 1000 + delay->tv_nsec / 1000000;
  return 0;
}

static void set_monitored(struct gpu_info *device, bool monitored) {
  (void)device;
  if (monitored)
    ++starts;
  else
    ++stops;
}

static void static_info(struct gpu_info *device) {
  snprintf(device->static_info.device_name, sizeof(device->static_info.device_name), "GPU \"fixture\"\n\xff");
  SET_VALID(gpuinfo_device_name_valid, device->static_info.valid);
}

static void refresh_device(struct gpu_info *device) {
  struct gpuinfo_dynamic_info *dynamic = &device->dynamic_info;
  RESET_ALL(dynamic->valid);
  SET_GPUINFO_DYNAMIC(dynamic, gpu_util_rate, 50);
  device->gpu_util_rate_measured = true;
  SET_GPUINFO_DYNAMIC(dynamic, gpu_temp, 60);
  SET_GPUINFO_DYNAMIC(dynamic, gpu_hotspot_temp, 75);
  SET_GPUINFO_DYNAMIC(dynamic, mem_temp, 80);
  SET_GPUINFO_DYNAMIC(dynamic, ecc_corrected, 3);
  SET_GPUINFO_DYNAMIC(dynamic, ecc_uncorrected, 0);
  SET_GPUINFO_DYNAMIC(dynamic, power_draw, 150000);
  SET_GPUINFO_DYNAMIC(dynamic, power_draw_max, mode("power_limit") ? 300000 : 0);
}

static void processes(struct gpu_info *device) {
  if (device->processes_array_size < 1) {
    device->processes = calloc(1, sizeof(*device->processes));
    device->processes_array_size = 1;
  }
  struct gpu_process *process = &device->processes[0];
  RESET_ALL(process->valid);
  if (mode("video"))
    process->type = gpu_process_graphical | gpu_process_video;
  else if (mode("idle"))
    process->type = gpu_process_idle;
  else
    process->type = gpu_process_compute;
  process->pid = getpid();
  SET_GPUINFO_PROCESS(process, gpu_usage, 7);
  SET_GPUINFO_PROCESS(process, encode_usage, 3);
  SET_GPUINFO_PROCESS(process, decode_usage, 4);
  SET_GPUINFO_PROCESS(process, gpu_memory_usage, 1ULL << 20);
  device->processes_count = 1;
}

static void shutdown_backend(void) {
  set_monitored(&test_device, false);
}

static struct gpu_vendor test_vendor = {
    .shutdown = shutdown_backend,
    .populate_static_info = static_info,
    .refresh_dynamic_info = refresh_device,
    .refresh_running_processes = processes,
    .set_monitored = set_monitored,
    .name = "Snapshot2 fixture",
};

static bool snapshot2_test_init(unsigned *count, struct list_head *devices) {
  register_gpu_vendor(&test_vendor);
  if (mode("no_gpu")) {
    *count = 0;
    return true;
  }
  *count = 1;
  test_device.vendor = &test_vendor;
  list_add_tail(&test_device.list, devices);
  return true;
}

int main(int argc, char **argv) {
  CHECK(argc >= 2);
  if (argc < 3 || strcmp(argv[2], hostile_argument) != 0) {
    char *args[] = {argv[0], argv[1], (char *)hostile_argument, argc >= 3 ? argv[2] : NULL, NULL};
    execv("/proc/self/exe", args);
    perror("execv");
    return EXIT_FAILURE;
  }
  test_case = argv[1];
  FILE *capture = tmpfile();
  CHECK(capture);
  fflush(stdout);
  int original_stdout = dup(STDOUT_FILENO);
  CHECK(original_stdout >= 0 && dup2(fileno(capture), STDOUT_FILENO) >= 0);
  char *args[] = {"nvtop", "-S", NULL};
  int result = nvtop_snapshot2_main(2, args);
  fflush(stdout);
  CHECK(dup2(original_stdout, STDOUT_FILENO) >= 0 && close(original_stdout) == 0);
  rewind(capture);
  char json[16384];
  size_t length = fread(json, 1, sizeof(json) - 1, capture);
  json[length] = '\0';
  CHECK(!ferror(capture) && feof(capture));
  fclose(capture);

  if (mode("no_gpu")) {
    CHECK(result == EXIT_SUCCESS && starts == 0);
    CHECK(strcmp(json, "No GPU to monitor.\n") == 0);
    return EXIT_SUCCESS;
  }
  CHECK(result == EXIT_SUCCESS && starts == 1 && stops == 1);
  // Two samples taken for the rates
  CHECK(elapsed_ms == 100);
  CHECK(json[0] == '[' && !strstr(json, "null") && !strstr(json, "%"));
  CHECK(strstr(json, "\"device_name\": \"GPU \\\"fixture\\\"\\n\\ufffd\",\n"));
  CHECK(strstr(json, "\"temp\": 60,\n"));
  CHECK(strstr(json, "\"hotspot_temp\": 75,\n"));
  CHECK(strstr(json, "\"mem_temp\": 80,\n"));
  CHECK(strstr(json, "\"ecc_corrected\": 3,\n"));
  CHECK(strstr(json, "\"ecc_uncorrected\": 0,\n"));
  CHECK(strstr(json, "\"power_draw\": 150,\n"));
  if (mode("power_limit")) {
    CHECK(strstr(json, "\"power_util\": 50,\n"));
    CHECK(strstr(json, "\"effective_load\": 25,\n"));
  } else {
    CHECK(!strstr(json, "\"power_util\""));
    CHECK(!strstr(json, "\"effective_load\""));
  }
  // The newline of the command line is read as a space, the invalid byte is replaced
  CHECK(strstr(json, "q\\\"b\\\\s n\\ufffd"));
  CHECK(strstr(json, "\"username\": \""));
  CHECK(strstr(json, "\"gpu_util\": 7,\n"));
  CHECK(strstr(json, "\"encoder_util\": 3,\n"));
  CHECK(strstr(json, "\"decoder_util\": 4,\n"));
  CHECK(strstr(json, "\"mem_used\": 1048576,\n"));
  const char *expected_type = mode("video") ? "graphical_video" : mode("idle") ? "idle" : "compute";
  char type_line[64];
  snprintf(type_line, sizeof(type_line), "\"process_type\": \"%s\",\n", expected_type);
  CHECK(strstr(json, type_line));
  char pid_line[64];
  snprintf(pid_line, sizeof(pid_line), "\"pid\": \"%d\"\n", (int)getpid());
  CHECK(strstr(json, pid_line));
  if (argc >= 4 && strcmp(argv[3], "--emit") == 0)
    fputs(json, stdout);
  return EXIT_SUCCESS;
}
