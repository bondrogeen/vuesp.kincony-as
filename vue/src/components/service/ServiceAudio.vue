<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, ref, useTemplateRef, watch } from 'vue';

import {
  VAlert,
  VBadge,
  VButton,
  VCard,
  VIcon,
  VLoader,
  VNumberStepper,
  VSegmentedControl,
  VSlider,
  VTextField,
  downloadBlob,
} from 'vuesp-components/components';

import { useLocale } from '@/composables/useLocale';
import { API } from '@/utils/const';

type TStorage = 'fs' | 'sd';
type TNoticeVariant = 'info' | 'success' | 'warning' | 'error';

interface IAudioStatus {
  state: boolean;
  recording: boolean;
  playing: boolean;
  recordFile: string;
  playFile: string;
  recordElapsedMs: number;
  recordMaxMs: number;
  playPositionMs: number;
  playDurationMs: number;
  playLoop: boolean;
  micLevel: number;
  micGain: number;
  volume: number;
  fsFree: number;
  sdReady: boolean;
  sdFree: number;
}

interface IAudioFile {
  name: string;
  file: string;
  size: number;
}

interface IAudioFilesResponse {
  state: boolean;
  ready?: boolean;
  storage?: string;
  files?: IAudioFile[];
}

interface IAudioStateResponse {
  state: boolean;
  ready?: boolean;
  file?: string;
}

interface IAudioSettingsResponse {
  state: boolean;
  micGain?: number;
  volume?: number;
}

interface INotice {
  variant: TNoticeVariant;
  text: string;
}

const MIC_GAIN_MIN = 1;
const MIC_GAIN_MAX = 32;
const MIC_GAIN_DEFAULT = 16;
const VOLUME_MIN = 0;
const VOLUME_MAX = 100;
const VOLUME_DEFAULT = 100;
const SETTINGS_DEBOUNCE_MS = 250;

const { $t } = useLocale();

const status = ref<IAudioStatus>({
  state: false,
  recording: false,
  playing: false,
  recordFile: '',
  playFile: '',
  recordElapsedMs: 0,
  recordMaxMs: 0,
  playPositionMs: 0,
  playDurationMs: 0,
  playLoop: false,
  micLevel: 0,
  micGain: MIC_GAIN_DEFAULT,
  volume: VOLUME_DEFAULT,
  fsFree: 0,
  sdReady: false,
  sdFree: 0,
});

const online = ref(true);
const notice = ref<INotice | null>(null);
const files = ref<IAudioFile[]>([]);
const filesLoading = ref(false);
const filesError = ref('');
const filesStorage = ref<TStorage>('fs');
const uploadOpen = ref(false);
const recordName = ref('');
const recordSeconds = ref(60);
const recordBusy = ref(false);
const playBusy = ref<string | null>(null);
const loopPrefs = ref<Record<string, boolean>>({});
const uploadName = ref('');
const selectedUpload = ref<File | null>(null);
const uploadBusy = ref(false);
const uploadInput = useTemplateRef<HTMLInputElement>('uploadInput');
const micGainSetting = ref(MIC_GAIN_DEFAULT);
const volumeSetting = ref(VOLUME_DEFAULT);
const settingsDirty = ref(false);
const settingsBusy = ref(false);

let pollTimer: number | null = null;
let filesSeq = 0;
let wasRecording = status.value.recording;
let settingsTimer: number | null = null;
let settingsSeq = 0;

const storageItems = computed(() => [
  { label: $t('audio.flash'), value: 'fs', disabled: status.value.recording },
  { label: $t('audio.sd'), value: 'sd', disabled: status.value.recording || !status.value.sdReady },
]);

const storageLabel = computed(() =>
  filesStorage.value === 'sd' ? $t('audio.sd') : $t('audio.flash'),
);

const recordProgress = computed(() => {
  const max = status.value.recordMaxMs;
  if (max <= 0) return 0;
  return Math.min(100, Math.max(0, (status.value.recordElapsedMs / max) * 100));
});

const playProgress = computed(() => {
  const duration = status.value.playDurationMs;
  if (duration <= 0) return 0;
  return Math.min(100, Math.max(0, (status.value.playPositionMs / duration) * 100));
});

const micLevel = computed(() => Math.min(100, Math.max(0, status.value.micLevel)));

const setNotice = (variant: TNoticeVariant, text: string): void => {
  notice.value = { variant, text };
};

const requestJson = async <T>(url: string, init?: RequestInit): Promise<T> => {
  const response = await fetch(url, { cache: 'no-store', ...init });
  if (!response.ok) throw new Error(String(response.status));
  return (await response.json()) as T;
};

const formatTime = (ms: number): string => {
  const total = Math.max(0, Math.floor(ms / 1000));
  const minutes = Math.floor(total / 60);
  const seconds = total % 60;
  return `${String(minutes).padStart(2, '0')}:${String(seconds).padStart(2, '0')}`;
};

const formatSize = (bytes: number): string => {
  if (bytes >= 1024 * 1024) return `${(bytes / (1024 * 1024)).toFixed(1)} ${$t('audio.mb')}`;
  return `${(bytes / 1024).toFixed(1)} ${$t('audio.kb')}`;
};

const baseName = (path: string): string => {
  const parts = path.split(/[\\/]/);
  return parts[parts.length - 1] || path;
};

const fileExt = (name: string): string => {
  const match = /\.([^.]+)$/.exec(name);
  return match ? match[1].toUpperCase().slice(0, 4) : 'FILE';
};

const clampSetting = (value: unknown, min: number, max: number, fallback: number): number => {
  if (typeof value !== 'number' || !Number.isFinite(value)) return fallback;
  const rounded = Math.round(value);
  return Math.min(max, Math.max(min, rounded));
};

const clearSettingsTimer = (): void => {
  if (settingsTimer === null) return;
  window.clearTimeout(settingsTimer);
  settingsTimer = null;
};

const playPath = (file: string): string => (filesStorage.value === 'sd' ? `sd:${file}` : file);
const fileKey = (file: IAudioFile): string => `${filesStorage.value}:${file.file}`;
const isPlayingFile = (file: IAudioFile): boolean =>
  status.value.playing && status.value.playFile === playPath(file.file);
const isLoopFile = (file: IAudioFile): boolean =>
  isPlayingFile(file) ? status.value.playLoop : Boolean(loopPrefs.value[fileKey(file)]);

const loadFiles = async (): Promise<void> => {
  const seq = ++filesSeq;
  filesLoading.value = true;
  filesError.value = '';
  try {
    const storage = filesStorage.value;
    const data = await requestJson<IAudioFilesResponse>(`${API}/audio/files?storage=${storage}`);
    if (seq !== filesSeq) return;
    if (!data.state) {
      files.value = [];
      filesError.value = data.ready === false ? $t('audio.sdNotReadyHint') : $t('audio.filesLoadError');
      return;
    }
    files.value = Array.isArray(data.files) ? data.files : [];
  } catch {
    if (seq === filesSeq) {
      files.value = [];
      filesError.value = $t('audio.filesLoadError');
    }
  } finally {
    if (seq === filesSeq) filesLoading.value = false;
  }
};

const loadStatus = async (): Promise<void> => {
  try {
    const data = await requestJson<IAudioStatus>(`${API}/audio`);
    const micGainValue = clampSetting(data.micGain, MIC_GAIN_MIN, MIC_GAIN_MAX, MIC_GAIN_DEFAULT);
    const volumeValue = clampSetting(data.volume, VOLUME_MIN, VOLUME_MAX, VOLUME_DEFAULT);
    status.value = { ...data, micGain: micGainValue, volume: volumeValue };
    if (!settingsDirty.value) {
      micGainSetting.value = micGainValue;
      volumeSetting.value = volumeValue;
    }
    if (!online.value) {
      online.value = true;
      if (notice.value?.variant === 'error' && notice.value.text === $t('audio.statusError')) {
        notice.value = null;
      }
    }
    if (!data.sdReady && filesStorage.value === 'sd') {
      filesStorage.value = 'fs';
    }
    if (wasRecording && !data.recording) void loadFiles();
    wasRecording = data.recording;
  } catch {
    if (online.value) {
      online.value = false;
      setNotice('error', $t('audio.statusError'));
    }
  }
};

const saveSettings = async (): Promise<void> => {
  const micGain = micGainSetting.value;
  const volume = volumeSetting.value;
  const seq = ++settingsSeq;
  settingsBusy.value = true;

  const params = new URLSearchParams({
    micGain: String(micGain),
    volume: String(volume),
  });

  try {
    const data = await requestJson<IAudioSettingsResponse>(
      `${API}/audio/settings?${params.toString()}`,
      { method: 'POST' },
    );
    if (seq !== settingsSeq) return;
    const isUnchanged =
      settingsTimer === null &&
      micGainSetting.value === micGain &&
      volumeSetting.value === volume;
    if (!data.state) {
      setNotice('error', $t('audio.settingsError'));
      if (isUnchanged) settingsDirty.value = false;
      return;
    }
    const savedMicGain = clampSetting(data.micGain, MIC_GAIN_MIN, MIC_GAIN_MAX, micGain);
    const savedVolume = clampSetting(data.volume, VOLUME_MIN, VOLUME_MAX, volume);
    if (isUnchanged) {
      micGainSetting.value = savedMicGain;
      volumeSetting.value = savedVolume;
      settingsDirty.value = false;
      status.value = { ...status.value, micGain: savedMicGain, volume: savedVolume };
    }
  } catch {
    if (seq !== settingsSeq) return;
    setNotice('error', $t('audio.settingsError'));
    const isUnchanged =
      settingsTimer === null &&
      micGainSetting.value === micGain &&
      volumeSetting.value === volume;
    if (isUnchanged) settingsDirty.value = false;
  } finally {
    if (seq === settingsSeq) settingsBusy.value = false;
  }
};

const onSettingsChange = (): void => {
  settingsDirty.value = true;
  clearSettingsTimer();
  settingsTimer = window.setTimeout(() => {
    settingsTimer = null;
    void saveSettings();
  }, SETTINGS_DEBOUNCE_MS);
};

const onMicGainChange = (value: number): void => {
  micGainSetting.value = clampSetting(value, MIC_GAIN_MIN, MIC_GAIN_MAX, MIC_GAIN_DEFAULT);
  onSettingsChange();
};

const onVolumeChange = (value: number): void => {
  volumeSetting.value = clampSetting(value, VOLUME_MIN, VOLUME_MAX, VOLUME_DEFAULT);
  onSettingsChange();
};

const onFilesStorage = (value: string | number): void => {
  if (status.value.recording) return;
  filesStorage.value = value === 'sd' ? 'sd' : 'fs';
};

const startRecord = async (): Promise<void> => {
  if (recordBusy.value || status.value.recording) return;
  recordBusy.value = true;
  notice.value = null;

  const params = new URLSearchParams({
    action: 'start',
    storage: filesStorage.value,
    seconds: String(recordSeconds.value),
  });
  const name = recordName.value.trim();
  if (name) params.set('name', name);

  try {
    const data = await requestJson<IAudioStateResponse>(`${API}/audio/record?${params.toString()}`, {
      method: 'POST',
    });
    if (!data.state) {
      if (data.ready === false) setNotice('warning', $t('audio.sdNotReadyHint'));
      else setNotice('error', $t('audio.recordStartError'));
      return;
    }
    setNotice('success', $t('audio.recordingStarted'));
    recordName.value = '';
    await loadStatus();
    void loadFiles();
  } catch {
    setNotice('error', $t('audio.recordStartError'));
  } finally {
    recordBusy.value = false;
  }
};

const stopRecord = async (): Promise<void> => {
  if (recordBusy.value) return;
  recordBusy.value = true;
  notice.value = null;

  try {
    const params = new URLSearchParams({ action: 'stop', storage: filesStorage.value });
    const data = await requestJson<IAudioStateResponse>(`${API}/audio/record?${params.toString()}`, {
      method: 'POST',
    });
    if (!data.state) {
      setNotice('error', $t('audio.recordStopError'));
      return;
    }
    setNotice('success', $t('audio.recordStopped'));
    await loadStatus();
    await loadFiles();
  } catch {
    setNotice('error', $t('audio.recordStopError'));
  } finally {
    recordBusy.value = false;
  }
};

const startPlayback = async (file: IAudioFile, loop = isLoopFile(file)): Promise<void> => {
  if (playBusy.value) return;
  const key = fileKey(file);
  playBusy.value = key;
  notice.value = null;

  const params = new URLSearchParams({
    storage: filesStorage.value,
    file: file.file,
    loop: loop ? '1' : '0',
  });

  try {
    const data = await requestJson<IAudioStateResponse>(`${API}/audio/play?${params.toString()}`, {
      method: 'POST',
    });
    if (!data.state) {
      if (data.ready === false) setNotice('warning', $t('audio.sdNotReadyHint'));
      else setNotice('error', $t('audio.playError'));
      return;
    }
    await loadStatus();
  } catch {
    setNotice('error', $t('audio.playError'));
  } finally {
    playBusy.value = null;
  }
};

const stopPlayback = async (): Promise<void> => {
  if (playBusy.value) return;
  playBusy.value = 'stop';
  notice.value = null;

  try {
    const data = await requestJson<IAudioStateResponse>(`${API}/audio/stop`, { method: 'POST' });
    if (!data.state) {
      setNotice('error', $t('audio.stopError'));
      return;
    }
    await loadStatus();
  } catch {
    setNotice('error', $t('audio.stopError'));
  } finally {
    playBusy.value = null;
  }
};

const onLoopChange = async (file: IAudioFile, value: boolean): Promise<void> => {
  const key = fileKey(file);
  loopPrefs.value = { ...loopPrefs.value, [key]: value };
  if (isPlayingFile(file)) await startPlayback(file, value);
};

const downloadFile = async (file: IAudioFile): Promise<void> => {
  try {
    const params = new URLSearchParams({ storage: filesStorage.value, file: file.file });
    const response = await fetch(`${API}/audio/file?${params.toString()}`, { cache: 'no-store' });
    if (!response.ok) throw new Error(String(response.status));
    const blob = await response.blob();
    downloadBlob(blob, file.name, /\.mp3$/i.test(file.name) ? 'audio/mpeg' : 'audio/wav');
  } catch {
    setNotice('error', $t('audio.downloadError'));
  }
};

const deleteFile = async (file: IAudioFile): Promise<void> => {
  if (!window.confirm($t('audio.deleteConfirm', { name: file.name }))) return;

  try {
    const params = new URLSearchParams({ storage: filesStorage.value, file: file.file });
    const data = await requestJson<IAudioStateResponse>(`${API}/audio/file?${params.toString()}`, {
      method: 'DELETE',
    });
    if (!data.state) {
      setNotice('error', $t('audio.deleteError'));
      return;
    }
    setNotice('success', $t('audio.deleted'));
    await loadFiles();
    await loadStatus();
  } catch {
    setNotice('error', $t('audio.deleteError'));
  }
};

const openUploadPicker = (): void => {
  uploadInput.value?.click();
};

const openUploadPanel = (): void => {
  uploadOpen.value = true;
  openUploadPicker();
};

const onUploadInput = (event: Event): void => {
  const target = event.target as HTMLInputElement;
  selectedUpload.value = target.files?.item(0) ?? null;
  target.value = '';
};

const uploadSelected = async (): Promise<void> => {
  const file = selectedUpload.value;
  if (!file || uploadBusy.value) return;
  if (!/\.(wav|mp3)$/i.test(file.name)) {
    setNotice('error', $t('audio.uploadWavOnly'));
    return;
  }

  uploadBusy.value = true;
  notice.value = null;

  const params = new URLSearchParams({ storage: filesStorage.value });
  const name = uploadName.value.trim();
  if (name) params.set('name', name);

  const body = new FormData();
  body.append('file', file, file.name);

  try {
    const response = await fetch(`${API}/audio/upload?${params.toString()}`, {
      method: 'POST',
      body,
      cache: 'no-store',
    });
    let data: IAudioStateResponse | null = null;
    try {
      data = (await response.json()) as IAudioStateResponse;
    } catch {
      data = null;
    }
    if (!response.ok) {
      if (response.status === 413) setNotice('error', $t('audio.uploadTooLarge'));
      else if (response.status === 409) setNotice('error', $t('audio.uploadBusy'));
      else setNotice('error', $t('audio.uploadError'));
      return;
    }
    if (!data?.state) {
      if (data?.ready === false) setNotice('warning', $t('audio.sdNotReadyHint'));
      else setNotice('error', $t('audio.uploadError'));
      return;
    }
    setNotice('success', $t('audio.uploaded'));
    selectedUpload.value = null;
    uploadName.value = '';
    await loadFiles();
  } catch {
    setNotice('error', $t('audio.uploadError'));
  } finally {
    uploadBusy.value = false;
  }
};

watch(filesStorage, (value, oldValue) => {
  if (value !== oldValue) files.value = [];
  void loadFiles();
});

onMounted(() => {
  void loadStatus();
  void loadFiles();
  pollTimer = window.setInterval(() => {
    void loadStatus();
  }, 1000);
});

onBeforeUnmount(() => {
  if (pollTimer !== null) {
    window.clearInterval(pollTimer);
    pollTimer = null;
  }
  clearSettingsTimer();
});
</script>

<template>
  <div class="space-y-4">
    <input
      ref="uploadInput"
      type="file"
      class="hidden"
      accept=".wav,.mp3,audio/wav,audio/mpeg"
      @change="onUploadInput"
    />

    <VAlert v-if="notice" :variant="notice.variant" dismissible @dismiss="notice = null">
      {{ notice.text }}
    </VAlert>

    <VAlert v-if="!status.sdReady" variant="warning" :title="$t('audio.sdNotReady')">
      {{ $t('audio.sdNotReadyHint') }}
    </VAlert>

    <div class="grid grid-cols-1 gap-4 xl:grid-cols-5">
      <div class="space-y-4 xl:col-span-2">
        <!-- Now Playing -->
        <VCard variant="glass" padding="none">
          <div class="space-y-4 p-4 sm:p-5">
            <div class="flex items-center justify-between gap-2">
              <h2 class="text-sm font-semibold">{{ $t('audio.playState') }}</h2>
              <VBadge v-if="status.playing && status.playLoop" color="cyan" size="sm">
                {{ $t('audio.loop') }}
              </VBadge>
            </div>

            <div class="flex items-start gap-3">
              <span
                class="grid size-14 shrink-0 place-items-center rounded-xl transition-colors"
                :class="
                  status.playing
                    ? 'bg-cyan-main/10 text-cyan-main'
                    : 'bg-gray-dark-40/5 text-gray-main'
                "
              >
                <VIcon name="speaker" :size="28" />
              </span>

              <div class="min-w-0 flex-1 space-y-2">
                <p
                  v-if="status.playing"
                  class="truncate text-base font-semibold"
                  :title="baseName(status.playFile)"
                >
                  {{ baseName(status.playFile) }}
                </p>
                <p v-else class="text-sm font-medium text-gray-dark-25 dark:text-gray-main">
                  {{ $t('audio.notPlaying') }}
                </p>

                <p
                  v-if="status.playing"
                  class="text-xs tabular-nums text-gray-dark-25 dark:text-gray-main"
                >
                  {{ formatTime(status.playPositionMs) }} /
                  {{ formatTime(status.playDurationMs) }}
                </p>
                <p v-else class="text-xs text-gray-dark-25 dark:text-gray-main">
                  {{ $t('audio.playHint') }}
                </p>

                <div
                  class="h-2 overflow-hidden rounded-full bg-gray-dark-40/10 dark:bg-white/10"
                  role="progressbar"
                  :aria-valuemin="0"
                  :aria-valuemax="100"
                  :aria-valuenow="Math.round(playProgress)"
                  :aria-label="$t('audio.playState')"
                >
                  <div
                    class="h-full rounded-full bg-cyan-main transition-all"
                    :style="{ width: `${playProgress}%` }"
                  ></div>
                </div>
              </div>

              <VButton
                v-if="status.playing"
                type="icon"
                size="md"
                color="red"
                variant="soft"
                :loading="playBusy === 'stop'"
                :disabled="playBusy !== null"
                :title="$t('audio.stop')"
                :aria-label="$t('audio.stop')"
                @click="stopPlayback"
              >
                <VIcon name="stop-circle" :size="16" />
              </VButton>
            </div>

            <div class="space-y-1">
              <VSlider
                size="sm"
                :model-value="volumeSetting"
                :min="VOLUME_MIN"
                :max="VOLUME_MAX"
                :step="5"
                :label="$t('audio.volume')"
                :show-value="false"
                @update:model-value="onVolumeChange"
              />
              <div class="flex items-center justify-between gap-2 text-xs">
                <p class="text-gray-dark-25 dark:text-gray-main">
                  {{ $t('audio.volumeHint') }}
                </p>
                <span class="shrink-0 font-medium tabular-nums text-gray-dark-25 dark:text-gray-main">
                  {{ volumeSetting }}%
                </span>
              </div>
            </div>
          </div>
        </VCard>

        <!-- Recorder -->
        <VCard variant="glass" padding="none">
          <div class="space-y-4 p-4 sm:p-5">
            <div class="flex flex-wrap items-center justify-between gap-2">
              <h2 class="text-sm font-semibold">{{ $t('audio.recordTitle') }}</h2>
              <div class="flex flex-wrap items-center gap-2">
                <VBadge v-if="status.recording" color="red" size="sm">
                  {{ $t('audio.recording') }}
                </VBadge>
                <VBadge color="gray" size="sm">
                  {{ $t('audio.recordTarget', { storage: storageLabel }) }}
                </VBadge>
              </div>
            </div>

            <div class="flex items-end gap-3">
              <VButton
                size="md"
                color="red"
                :variant="status.recording ? 'outline' : 'solid'"
                :loading="recordBusy"
                @click="status.recording ? stopRecord() : startRecord()"
              >
                <VIcon :name="status.recording ? 'stop-circle' : 'play-circle'" :size="16" />
                {{ status.recording ? $t('audio.recordStop') : $t('audio.recordStart') }}
              </VButton>

              <div class="min-w-0 flex-1 space-y-2 pb-1 text-right">
                <template v-if="status.recording">
                  <div class="flex items-center justify-between gap-2">
                    <p class="min-w-0 truncate text-sm font-medium" :title="baseName(status.recordFile)">
                      {{ baseName(status.recordFile) }}
                    </p>
                    <span class="shrink-0 text-xs tabular-nums text-gray-dark-25 dark:text-gray-main">
                      {{ formatTime(status.recordElapsedMs) }} /
                      {{ formatTime(status.recordMaxMs) }}
                    </span>
                  </div>
                  <div
                    class="h-2 overflow-hidden rounded-full bg-gray-dark-40/10 dark:bg-white/10"
                    role="progressbar"
                    :aria-valuemin="0"
                    :aria-valuemax="100"
                    :aria-valuenow="Math.round(recordProgress)"
                    :aria-label="$t('audio.recordState')"
                  >
                    <div
                      class="h-full rounded-full bg-red-main transition-all"
                      :style="{ width: `${recordProgress}%` }"
                    ></div>
                  </div>
                </template>
                <p v-else class="text-xs text-gray-dark-25 dark:text-gray-main">
                  {{ $t('audio.notRecording') }}
                </p>
              </div>
            </div>

            <div class="space-y-1">
              <div class="flex items-center justify-between gap-2 text-xs">
                <span class="text-gray-dark-25 dark:text-gray-main">{{ $t('audio.micLevel') }}</span>
                <span class="shrink-0 font-medium tabular-nums">{{ micLevel }}%</span>
              </div>
              <div
                class="h-2 overflow-hidden rounded-full bg-gray-dark-40/10 dark:bg-white/10"
                role="progressbar"
                :aria-valuemin="0"
                :aria-valuemax="100"
                :aria-valuenow="Math.round(micLevel)"
                :aria-label="$t('audio.micLevel')"
              >
                <div
                  class="h-full rounded-full bg-cyan-main transition-all"
                  :style="{ width: `${micLevel}%` }"
                ></div>
              </div>
            </div>

            <div class="grid grid-cols-1 gap-3 sm:grid-cols-2 sm:items-end">
              <VTextField
                v-model="recordName"
                size="sm"
                hide-message
                :label="$t('audio.fileName')"
                :placeholder="$t('audio.fileNamePlaceholder')"
                :disabled="status.recording"
              />
              <div class="space-y-1">
                <p class="text-xs text-gray-dark-25 dark:text-gray-main">{{ $t('audio.duration') }}</p>
                <VNumberStepper
                  v-model="recordSeconds"
                  size="sm"
                  :min="1"
                  :max="600"
                  :step="1"
                  :disabled="status.recording"
                />
              </div>
            </div>

            <div class="space-y-1">
              <VSlider
                size="sm"
                :model-value="micGainSetting"
                :min="MIC_GAIN_MIN"
                :max="MIC_GAIN_MAX"
                :step="1"
                :label="$t('audio.micGain')"
                :show-value="false"
                @update:model-value="onMicGainChange"
              />
              <div class="flex items-center justify-between gap-2 text-xs">
                <p class="text-gray-dark-25 dark:text-gray-main">
                  {{ $t('audio.micGainHint') }}
                </p>
                <span class="shrink-0 font-medium tabular-nums text-gray-dark-25 dark:text-gray-main">
                  ×{{ micGainSetting }}
                </span>
              </div>
            </div>
          </div>
        </VCard>
      </div>

      <!-- Library -->
      <div class="xl:col-span-3">
        <VCard variant="glass" padding="none">
          <div class="flex flex-wrap items-center gap-2 border-b border-gray-light-10/70 px-4 py-3 dark:border-white/10">
            <div class="flex items-center gap-2">
              <h2 class="text-sm font-semibold">{{ $t('audio.filesTitle') }}</h2>
              <VBadge color="gray" size="sm">{{ files.length }}</VBadge>
            </div>

            <div class="ml-auto flex flex-wrap items-center gap-2">
              <VSegmentedControl
                size="sm"
                :model-value="filesStorage"
                :items="storageItems"
                @update:model-value="onFilesStorage"
              />
              <VButton
                type="icon"
                size="sm"
                variant="ghost"
                color="gray"
                :loading="filesLoading"
                :title="$t('audio.refresh')"
                :aria-label="$t('audio.refresh')"
                @click="loadFiles"
              >
                <VIcon name="refresh" :size="16" />
              </VButton>
              <VButton
                size="sm"
                color="cyan"
                variant="soft"
                :aria-expanded="uploadOpen"
                @click="openUploadPanel"
              >
                <VIcon name="upload" :size="14" />
                {{ $t('audio.upload') }}
              </VButton>
            </div>
          </div>

          <div
            v-if="uploadOpen"
            class="border-b border-gray-light-10/70 bg-gray-dark-40/5 px-4 py-3 dark:border-white/10 dark:bg-black/20"
          >
            <div class="flex flex-col gap-3 sm:flex-row sm:flex-wrap sm:items-center">
              <div class="flex min-w-0 flex-1 items-center gap-2">
                <VButton size="sm" color="cyan" variant="soft" @click="openUploadPicker">
                  <VIcon name="upload" :size="14" />
                  {{ $t('audio.chooseFile') }}
                </VButton>
                <span class="min-w-0 truncate text-xs text-gray-dark-25 dark:text-gray-main">
                  {{ selectedUpload ? selectedUpload.name : $t('audio.selectWav') }}
                </span>
              </div>

              <VTextField
                v-model="uploadName"
                size="sm"
                class="w-full sm:w-48"
                hide-message
                :label="$t('audio.uploadName')"
                :placeholder="$t('audio.uploadNamePlaceholder')"
              />
              <VButton
                class="w-full shrink-0 sm:w-auto"
                color="cyan"
                variant="solid"
                :loading="uploadBusy"
                :disabled="!selectedUpload"
                @click="uploadSelected"
              >
                <VIcon name="upload" :size="16" />
                {{ $t('audio.upload') }}
              </VButton>
            </div>
          </div>

          <div v-if="filesLoading && files.length === 0" class="flex justify-center p-10">
            <VLoader />
          </div>

          <div v-else-if="filesError" class="p-4">
            <VAlert variant="error">{{ filesError }}</VAlert>
          </div>

          <div
            v-else-if="files.length === 0"
            class="flex flex-col items-center justify-center gap-3 px-4 py-10 text-center text-gray-dark-25 dark:text-gray-light-10"
          >
            <span class="grid size-12 place-items-center rounded-full bg-gray-dark-40/5 text-gray-main dark:bg-white/5">
              <VIcon name="speaker" :size="24" />
            </span>
            <div class="space-y-1">
              <p>{{ $t('audio.filesEmpty') }}</p>
              <p class="text-xs">{{ $t('audio.filesEmptyHint') }}</p>
            </div>
            <VButton
              v-if="!uploadOpen"
              size="sm"
              color="cyan"
              variant="soft"
              @click="openUploadPanel"
            >
              <VIcon name="upload" :size="14" />
              {{ $t('audio.upload') }}
            </VButton>
          </div>

          <div
            v-else
            class="scrollbar max-h-96 divide-y divide-gray-light-10/70 overflow-y-auto dark:divide-white/10"
          >
            <div
              v-for="file in files"
              :key="file.file"
              class="flex items-center gap-3 px-4 py-3 transition"
              :class="isPlayingFile(file) ? 'bg-cyan-main/5' : ''"
            >
              <span
                class="grid size-10 shrink-0 place-items-center rounded-lg text-xs font-semibold"
                :class="
                  isPlayingFile(file)
                    ? 'bg-cyan-main/10 text-cyan-main'
                    : 'bg-gray-dark-40/5 text-gray-main dark:bg-white/5'
                "
              >
                {{ fileExt(file.name) }}
              </span>

              <div class="min-w-0 flex-1">
                <p
                  class="truncate text-sm font-medium"
                  :class="isPlayingFile(file) ? 'text-cyan-main' : ''"
                  :title="file.name"
                >
                  {{ file.name }}
                </p>
                <p class="text-xs tabular-nums text-gray-dark-25 dark:text-gray-main">
                  {{ formatSize(file.size) }}
                </p>
              </div>

              <div class="flex shrink-0 items-center gap-1">
                <VButton
                  v-if="isPlayingFile(file)"
                  type="icon"
                  size="sm"
                  color="red"
                  variant="soft"
                  :loading="playBusy === fileKey(file)"
                  :title="$t('audio.stop')"
                  :aria-label="$t('audio.stop')"
                  @click="stopPlayback"
                >
                  <VIcon name="stop-circle" :size="16" />
                </VButton>
                <VButton
                  v-else
                  type="icon"
                  size="sm"
                  color="cyan"
                  variant="soft"
                  :loading="playBusy === fileKey(file)"
                  :disabled="playBusy !== null"
                  :title="$t('audio.play')"
                  :aria-label="$t('audio.play')"
                  @click="startPlayback(file)"
                >
                  <VIcon name="play-circle" :size="16" />
                </VButton>

                <VButton
                  type="icon"
                  size="sm"
                  :variant="isLoopFile(file) ? 'soft' : 'ghost'"
                  :color="isLoopFile(file) ? 'cyan' : 'gray'"
                  :title="$t('audio.loop')"
                  :aria-label="$t('audio.loop')"
                  v-bind="{ 'aria-pressed': isLoopFile(file) ? 'true' : 'false' }"
                  :disabled="playBusy !== null"
                  @click="onLoopChange(file, !isLoopFile(file))"
                >
                  <VIcon name="restart" :size="16" />
                </VButton>

                <VButton
                  type="icon"
                  size="sm"
                  variant="soft"
                  color="gray"
                  :title="$t('audio.download')"
                  :aria-label="$t('audio.download')"
                  @click="downloadFile(file)"
                >
                  <VIcon name="download" :size="16" />
                </VButton>
                <VButton
                  type="icon"
                  size="sm"
                  variant="soft"
                  color="red"
                  :title="$t('audio.delete')"
                  :aria-label="$t('audio.delete')"
                  @click="deleteFile(file)"
                >
                  <VIcon name="trash" :size="16" />
                </VButton>
              </div>
            </div>
          </div>

          <div class="flex flex-wrap items-center gap-x-4 gap-y-1 border-t border-gray-light-10/70 px-4 py-2 text-xs text-gray-dark-25 dark:border-white/10 dark:text-gray-main">
            <span>
              {{ $t('audio.fsFree') }}:
              <span class="tabular-nums">{{ online ? formatSize(status.fsFree) : '—' }}</span>
            </span>
            <span>
              {{ $t('audio.sdFree') }}:
              <span class="tabular-nums">
                {{ status.sdReady ? formatSize(status.sdFree) : '—' }}
              </span>
            </span>
            <span v-if="status.recording" class="font-medium text-red-main">
              {{ $t('audio.recording') }}
            </span>
          </div>
        </VCard>
      </div>
    </div>
  </div>
</template>
