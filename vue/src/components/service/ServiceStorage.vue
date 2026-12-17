<script setup lang="ts">
import { computed } from 'vue';
import { StorageCard } from 'vuesp-components/storage';

import { createFsAdapter } from '@/composables/storage/fsAdapter';
import { createSdAdapter } from '@/composables/storage/sdAdapter';
import { useStorageBrowser } from '@/composables/storage/useStorageBrowser';
import { useLocale } from '@/composables/useLocale';
import { VUESP_STORAGE } from '@/generated/vuespConfig';

const { getLocale } = useLocale();

const showFs = VUESP_STORAGE.fs;
const showSd = VUESP_STORAGE.sd.enabled;

const fs = showFs ? useStorageBrowser(createFsAdapter()) : null;
const sd = showSd ? useStorageBrowser(createSdAdapter()) : null;

const locale = computed(() => (getLocale() === 'en' ? 'en' : 'ru'));
const columns = computed(() => (Number(showFs) + Number(showSd) > 1 ? 'lg:grid-cols-2' : ''));
</script>

<template>
  <div class="grid grid-cols-1 lg:grid-cols-2 gap-4" :class="columns">
    <StorageCard v-if="fs" :browser="fs" :locale="locale" />
    <StorageCard v-if="sd" :browser="sd" :locale="locale" />
  </div>
</template>
