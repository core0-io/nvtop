/*
 *
 * Copyright (C) 2017-2022 Maxime Schmitt <maxime.schmitt91@gmail.com>
 *
 * This file is part of Nvtop.
 *
 * Nvtop is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Nvtop is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with nvtop.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include "nvtop/interface_v2.h"
#include "nvtop/extract_gpuinfo_common.h"
#include "nvtop/json/snapshot_writer.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static const char *process_type_name(enum gpu_process_type type) {
  switch ((unsigned)type) {
  case gpu_process_graphical:
    return "graphical";
  case gpu_process_compute:
    return "compute";
  case gpu_process_graphical_compute:
    return "graphical_compute";
  case gpu_process_video:
    return "video";
  case gpu_process_graphical | gpu_process_video:
    return "graphical_video";
  case gpu_process_compute | gpu_process_video:
    return "compute_video";
  case gpu_process_all_work:
    return "graphical_compute_video";
  case gpu_process_idle:
    return "idle";
  default:
    return "unknown";
  }
}

void print_snapshot_v2(FILE *output, struct list_head *devices) {
  struct gpu_info *device;
  struct gpu_process *process;

  fprintf(output, "[\n");
  list_for_each_entry(device, devices, list) {
    const char *indent_level_two = "  ";
    const char *indent_level_four = "   ";
    const char *indent_level_six = "     ";
    const char *indent_level_eight = "       ";

    const char *device_name_field = "device_name";
    const char *pdev_field = "pdev"; // e.g. 0000:01:00.0
    const char *gpu_clock_field = "gpu_clock";
    const char *mem_clock_field = "mem_clock";
    const char *temp_field = "temp";
    const char *hotspot_temp_field = "hotspot_temp";
    const char *mem_temp_field = "mem_temp";
    const char *fan_field = "fan_speed"; // RPM
    const char *fan_field_pct = "fan_speed_percentage";
    const char *power_field = "power_draw"; // mW
    const char *power_util_field = "power_util";
    const char *gpu_util_field = "gpu_util";
    const char *effective_load_field = "effective_load";
    const char *mem_util_field = "mem_util";
    const char *mem_used_field = "mem_used";
    const char *mem_free_field = "mem_free";
    const char *pcie_ingress_field = "pcie_ingress_rate"; // KB/s, traffic into the GPU
    const char *pcie_egress_field = "pcie_egress_rate";   // KB/s, traffic out of the GPU
    const char *encoder_util_field = "encoder_util";
    const char *decoder_util_field = "decoder_util";
    const char *ecc_corrected_field = "ecc_corrected";
    const char *ecc_uncorrected_field = "ecc_uncorrected";

    fprintf(output, "%s{\n", indent_level_two);

    // Device Name
    if (GPUINFO_STATIC_FIELD_VALID(&device->static_info, device_name)) {
      fprintf(output, "%s\"%s\": ", indent_level_four, device_name_field);
      print_json_string(output, device->static_info.device_name);
      fprintf(output, ",\n");
    }

    // PDev
    if (strlen(device->pdev) > 0) {
      fprintf(output, "%s\"%s\": \"%s\",\n", indent_level_four, pdev_field, device->pdev);
    }

    // GPU Clock Speed
    if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, gpu_clock_speed)) {
      fprintf(output, "%s\"%s\": %u,\n", indent_level_four, gpu_clock_field, device->dynamic_info.gpu_clock_speed);
    }

    // MEM Clock Speed
    if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, mem_clock_speed)) {
      fprintf(output, "%s\"%s\": %u,\n", indent_level_four, mem_clock_field, device->dynamic_info.mem_clock_speed);
    }

    // GPU Temperature, Celsius only
    if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, gpu_temp)) {
      fprintf(output, "%s\"%s\": %u,\n", indent_level_four, temp_field, device->dynamic_info.gpu_temp);
    }
    if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, gpu_hotspot_temp)) {
      fprintf(output, "%s\"%s\": %u,\n", indent_level_four, hotspot_temp_field, device->dynamic_info.gpu_hotspot_temp);
    }
    if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, mem_temp)) {
      fprintf(output, "%s\"%s\": %u,\n", indent_level_four, mem_temp_field, device->dynamic_info.mem_temp);
    }

    // Fan speed, modified
    if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, fan_speed)) {
      fprintf(output, "%s\"%s\": %u,\n", indent_level_four, fan_field_pct,
              device->dynamic_info.fan_speed > 100 ? 100 : device->dynamic_info.fan_speed);
    }
    if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, fan_rpm)) {
      fprintf(output, "%s\"%s\": %u,\n", indent_level_four, fan_field,
              device->dynamic_info.fan_rpm > 9999 ? 9999 : device->dynamic_info.fan_rpm);
    }

    // Memory used, new
    if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, used_memory)) {
      fprintf(output, "%s\"%s\": %llu,\n", indent_level_four, mem_used_field, device->dynamic_info.used_memory);
    }
    // Memory free, new
    if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, free_memory)) {
      fprintf(output, "%s\"%s\": %llu,\n", indent_level_four, mem_free_field, device->dynamic_info.free_memory);
    }
    // Cumulative ECC error counts
    if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, ecc_corrected)) {
      fprintf(output, "%s\"%s\": %llu,\n", indent_level_four, ecc_corrected_field, device->dynamic_info.ecc_corrected);
    }
    if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, ecc_uncorrected)) {
      fprintf(output, "%s\"%s\": %llu,\n", indent_level_four, ecc_uncorrected_field,
              device->dynamic_info.ecc_uncorrected);
    }
    // Memory PCIe ingress, new
    if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, pcie_rx)) {
      fprintf(output, "%s\"%s\": %u,\n", indent_level_four, pcie_ingress_field, device->dynamic_info.pcie_rx);
    }
    // Memory PCIe egress, new
    if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, pcie_tx)) {
      fprintf(output, "%s\"%s\": %u,\n", indent_level_four, pcie_egress_field, device->dynamic_info.pcie_tx);
    }
    // Encoder util, new
    if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, encoder_rate)) {
      fprintf(output, "%s\"%s\": %u,\n", indent_level_four, encoder_util_field, device->dynamic_info.encoder_rate);
    }
    // Decoder util, new
    if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, decoder_rate)) {
      fprintf(output, "%s\"%s\": %u,\n", indent_level_four, decoder_util_field, device->dynamic_info.decoder_rate);
    }

    // Power draw
    if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, power_draw)) {
      fprintf(output, "%s\"%s\": %u,\n", indent_level_four, power_field, device->dynamic_info.power_draw / 1000);
      if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, power_draw_max) &&
          device->dynamic_info.power_draw_max > 0) {
        fprintf(output, "%s\"%s\": %u,\n", indent_level_four, power_util_field,
                (device->dynamic_info.power_draw * 100) / device->dynamic_info.power_draw_max);
      }
    }

    // GPU Utilization
    if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, gpu_util_rate)) {
      fprintf(output, "%s\"%s\": %u,\n", indent_level_four, gpu_util_field, device->dynamic_info.gpu_util_rate);
    }
    // GPU utilisation weighted by the share of the power limit drawn
    if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, effective_load_rate)) {
      fprintf(output, "%s\"%s\": %u,\n", indent_level_four, effective_load_field,
              device->dynamic_info.effective_load_rate);
    }
    // Memory Utilization
    if (GPUINFO_DYNAMIC_FIELD_VALID(&device->dynamic_info, mem_util_rate)) {
      fprintf(output, "%s\"%s\": %u,\n", indent_level_four, mem_util_field, device->dynamic_info.mem_util_rate);
    }

    fprintf(output, "%s\"processes\": [\n", indent_level_four);
    // sizeof(&device->processes) / sizeof(struct gpu_process)
    size_t i = 0;
    while (i < device->processes_count) {
      fprintf(output, "%s{\n", indent_level_six);
      process = &device->processes[i];

      // Currently ignored fields:
      // Time-based fields:
      //  gfx_engine_used
      //  compute_engine_used
      //  enc_engine_used
      //  dec_engine_used
      // CPU fields:
      //  cpu_usage
      //  cpu_memory_virt
      //  cpu_memory_res
      // Meta field:
      //  sample_delta

      if (GPUINFO_PROCESS_FIELD_VALID(process, cmdline) && process->cmdline) {
        fprintf(output, "%s\"cmd\": ", indent_level_eight);
        print_json_string(output, process->cmdline);
        fprintf(output, ",\n");
      }

      if (GPUINFO_PROCESS_FIELD_VALID(process, user_name) && process->user_name) {
        fprintf(output, "%s\"username\": ", indent_level_eight);
        print_json_string(output, process->user_name);
        fprintf(output, ",\n");
      }

      if (GPUINFO_PROCESS_FIELD_VALID(process, gpu_usage)) {
        fprintf(output, "%s\"%s\": %u,\n", indent_level_eight, gpu_util_field, process->gpu_usage);
      }

      if (GPUINFO_PROCESS_FIELD_VALID(process, gpu_memory_usage)) {
        fprintf(output, "%s\"%s\": %llu,\n", indent_level_eight, mem_used_field, process->gpu_memory_usage);
      }

      if (GPUINFO_PROCESS_FIELD_VALID(process, gpu_memory_percentage)) {
        fprintf(output, "%s\"%s\": %u,\n", indent_level_eight, mem_util_field, process->gpu_memory_percentage);
      }

      if (GPUINFO_PROCESS_FIELD_VALID(process, gpu_cycles)) {
        fprintf(output, "%s\"gpu_cycles\": %" PRIu64 ",\n", indent_level_eight, process->gpu_cycles);
      }

      if (GPUINFO_PROCESS_FIELD_VALID(process, encode_usage)) {
        fprintf(output, "%s\"%s\": %u,\n", indent_level_eight, encoder_util_field, process->encode_usage);
      }

      if (GPUINFO_PROCESS_FIELD_VALID(process, decode_usage)) {
        fprintf(output, "%s\"%s\": %u,\n", indent_level_eight, decoder_util_field, process->decode_usage);
      }

      fprintf(output, "%s\"process_type\": \"%s\",\n", indent_level_eight, process_type_name(process->type));
      fprintf(output, "%s\"pid\": \"%d\"\n", indent_level_eight, (int)process->pid);

      fprintf(output, "%s}", indent_level_six);

      if (++i < device->processes_count) {
        fprintf(output, ",\n");
      } else {
        fprintf(output, "\n");
      }
    }

    fprintf(output, "%s]\n", indent_level_four);

    if (device->list.next == devices)
      fprintf(output, "%s}\n", indent_level_two);
    else
      fprintf(output, "%s},\n", indent_level_two);
  }
  fprintf(output, "]\n");
}
