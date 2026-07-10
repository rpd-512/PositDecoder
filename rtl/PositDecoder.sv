module PositDecoder(
    input  logic [15:0] posit_in,

    output logic sign,
    output logic [14:0] regime,
    output logic [1:0] exponent,
    output logic [11:0] fraction,
    output logic isZero,
    output logic isNaR
);
    assign sign = posit_in[15:0];

    always_comb begin
        if (posit_in == 0) begin
            isZero = 1'b1;
            isNaR = 1'b0;
        end else if (posit_in == {1'b1, 15{1'b0}}) begin
            isZero = 1'b0;
            isNaR = 1'b1;
        end else begin
            isZero = 1'b0;
            isNaR = 1'b0;
        end
    end

    wire k;



endmodule


module LDD4(
    input logic [3:0] in,
    output logic [1:0] out
);

endmodule