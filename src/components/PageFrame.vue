<template>
  <div class="reader-page page-frame">
    <div class="page-frame-back">
      <slot name="back"></slot>
    </div>
    <div class="page-frame-left">
      <slot name="left"></slot>
    </div>
    <div class="page-frame-center">
      <slot name="center"></slot>
    </div>
    <div class="page-frame-right">
      <slot name="right"></slot>
    </div>
    <slot name="dialog"></slot>
  </div>
</template>

<script>
export default {
  name: 'PageFrame'
}
</script>

<style lang="less">
.page-frame {
  width: 100%;
  height: 100%;
  position: relative;
  flex-direction: row;
}

/* Shared modal layer for every page using PageFrame.
   Dialog masks render above the rails and center content. */
.page-frame-dialog-mask {
  position: absolute;
  z-index: 40;
}

.page-frame-back {
  position: absolute;
  left: 8px;
  top: 8px;
  z-index: 20;
}

.page-frame-left {
  width: 68px;
  height: 100%;
  flex-shrink: 0;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  padding: 8px 0;
}

.page-frame-center {
  width: 0;
  min-width: 0;
  height: 100%;
  flex: 1;
  flex-direction: column;
}

.page-frame-right {
  width: 76px;
  height: 100%;
  flex-shrink: 0;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  padding: 5px 0;
}
</style>
