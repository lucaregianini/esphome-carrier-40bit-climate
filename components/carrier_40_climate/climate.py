import esphome.codegen as cg
from esphome.components import climate_ir

AUTO_LOAD = ["climate_ir"]

carrier_40_climate_ns = cg.esphome_ns.namespace("carrier_40_climate")
Carrier40Climate = carrier_40_climate_ns.class_(
    "Carrier40Climate", climate_ir.ClimateIR
)

CONFIG_SCHEMA = climate_ir.climate_ir_with_receiver_schema(Carrier40Climate)


async def to_code(config):
    await climate_ir.new_climate_ir(config)

