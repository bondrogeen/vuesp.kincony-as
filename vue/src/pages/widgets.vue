<script setup lang="ts">
import { computed, reactive } from 'vue';

import { createBlockContext } from 'vuesp-components/components';
import type { IBlockConfig } from 'vuesp-components/components';
import {
  bmsWidgetDefinition,
  buttonWidgetDefinition,
  chartWidgetDefinition,
  infoWidgetDefinition,
  switchWidgetDefinition,
  WidgetGrid,
  WidgetHost,
} from 'vuesp-components/widgets';
import type { IWidgetActionEvent, IWidgetDefinition, IWidgetGridItem, IWidgetInfoItem } from 'vuesp-components/widgets';
import { secToTime, toByte } from 'vuesp-components/helpers';

import { useConnection } from '@/composables/useConnection';
import { useLocale } from '@/composables/useLocale';
import { demoChartValues, demoDevice, demoEnvironment } from '@/demo/widgets';
import { KEY } from '@/generated/protocol';
import { useAppStore } from '@/stores/AppStore';

defineOptions({ name: 'WidgetsPage' });

type TWidgetType = 'bms' | 'info' | 'chart' | 'switch' | 'button';

const { main } = useConnection((send) => {
  send(KEY.INFO);
});

const { $t, i18n } = useLocale();
const appStore = useAppStore();

const DEFINITIONS: Record<TWidgetType, IWidgetDefinition> = {
  bms: bmsWidgetDefinition,
  info: infoWidgetDefinition,
  chart: chartWidgetDefinition,
  switch: switchWidgetDefinition,
  button: buttonWidgetDefinition,
};

const makeConfig = (id: TWidgetType, definition: IWidgetDefinition): IBlockConfig => ({
  id,
  type: definition.type,
  provider: 'device',
  bindings: { ...(definition.defaults ?? {}) },
  units: {},
});

const configs = reactive<Record<TWidgetType, IBlockConfig>>({
  bms: makeConfig('bms', bmsWidgetDefinition),
  info: makeConfig('info', infoWidgetDefinition),
  chart: makeConfig('chart', chartWidgetDefinition),
  switch: makeConfig('switch', switchWidgetDefinition),
  button: makeConfig('button', buttonWidgetDefinition),
});

const infoItems = computed<IWidgetInfoItem[]>(() => [
  { id: 'name', label: $t('widgetsDemo.device'), value: main.value.info.name || '—', icon: 'home' },
  { id: 'firmware', label: $t('widgetsDemo.firmware'), value: main.value.info.firmware.join('.') || '—', icon: 'file' },
  { id: 'uptime', label: $t('widgetsDemo.uptime'), value: secToTime(main.value.info.uptime), icon: 'timer' },
  { id: 'heap', label: $t('widgetsDemo.heap'), value: toByte(main.value.info.freeHeap), icon: 'ram' },
]);

const demoContext = computed(() =>
  createBlockContext('device', {
    device: demoDevice,
    info: {
      name: main.value.info.name,
      firmware: main.value.info.firmware,
      uptime: main.value.info.uptime,
      freeHeap: main.value.info.freeHeap,
      humidity: demoEnvironment.humidity,
      co2: demoEnvironment.co2,
      power: demoEnvironment.power,
      items: infoItems.value,
    },
    chart: { values: demoChartValues },
  }),
);

const onPress = () => {
  appStore.setNotification({ text: $t('widgetsDemo.pressed') });
};

const onWidgetAction = (event: IWidgetActionEvent) => {
  appStore.setNotification({ text: `${event.field}: ${String(event.value)} → ${JSON.stringify(event.command)}` });
};

const widgetProps = (type: TWidgetType) => ({
  definition: DEFINITIONS[type],
  config: configs[type],
  context: demoContext.value,
  widgetConfig: { locale: i18n.state.locale },
  t: $t,
  locale: i18n.state.locale,
  editable: true,
  'onUpdate:config': (next: IBlockConfig) => {
    configs[type] = next;
  },
  onPress,
  onAction: onWidgetAction,
});

const items = computed<IWidgetGridItem[]>(() => [
  { id: 'bms', component: WidgetHost, w: 6, h: 4, props: widgetProps('bms') },
  { id: 'info', component: WidgetHost, w: 3, h: 3, props: widgetProps('info') },
  { id: 'chart', component: WidgetHost, w: 3, h: 3, props: widgetProps('chart') },
  { id: 'switch', component: WidgetHost, w: 3, h: 2, props: widgetProps('switch') },
  { id: 'button', component: WidgetHost, w: 3, h: 2, props: widgetProps('button') },
]);
</script>

<template>
  <div class="space-y-6 pb-10">
    <div class="flex items-center justify-between">
      <h1>{{ $t('menu.widgets') }}</h1>
    </div>

    <WidgetGrid :items="items" />
  </div>
</template>
