<template>
  <div class="reader-page" :style="{flexDirection: 'row'}">
    <div class="left-rail">
      <slot name="left"></slot>
    </div>
    <div class="center-content">
      <slot name="center"></slot>
    </div>
    <div class="right-rail">
      <slot name="right"></slot>
    </div>
    <slot name="overlay"></slot>
  </div>
</template>

<script>
export default {
  name: 'PageFrame'
}
</script>
