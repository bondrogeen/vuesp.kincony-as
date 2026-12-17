<script setup lang="ts">
import ServiceAudio from '@/components/service/ServiceAudio.vue';
import { useLocale } from '@/composables/useLocale';

const { $t } = useLocale();
</script>

<template>
  <div class="space-y-6 pb-10">
    <div class="flex items-center justify-between">
      <h1>{{ $t('menu.audio') }}</h1>
    </div>

    <ServiceAudio />
  </div>
</template>
