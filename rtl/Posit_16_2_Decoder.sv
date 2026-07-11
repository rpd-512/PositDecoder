module Posit_16_2_Decoder(
    input  logic [15:0] posit_in,

    output logic        sign,
    output logic [14:0] regime,     // decoded signed regime value k, sign-extended
    output logic [1:0]  exponent,
    output logic [11:0] fraction,
    output logic        isZero,
    output logic        isNaR
);

    assign sign = posit_in[15];

    always_comb begin
        isZero = (posit_in == 16'h0000);
        isNaR  = (posit_in == 16'h8000);
    end

    logic              run_bit;     // value of the regime's repeated bit (posit_in[14])
    logic [15:0]        diff16;      // diff[i] = posit_in[i] ^ run_bit, zero-padded to 16 bits

    assign run_bit       = posit_in[14];
    assign diff16[13:0]  = posit_in[13:0] ^ {14{run_bit}}; // bit 14 excluded (always equal to itself)
    assign diff16[15:14] = 2'b00;                          // padding, always zero

    // --- leading-one detection over 16 bits using two 8-bit halves ---
    logic        any_hi, any_lo, terminated;
    logic [2:0]  local_hi, local_lo;
    logic [3:0]  term_pos;         // absolute bit index (0-15) of the terminating bit

    assign any_hi = |diff16[15:8];
    assign any_lo = |diff16[7:0];
    assign terminated = any_hi | any_lo;

    LOD8 lod_hi (.in(diff16[15:8]), .out(local_hi));
    LOD8 lod_lo (.in(diff16[7:0]),  .out(local_lo));

    // if the upper byte has the leading one, absolute index = 8 + local_hi,
    // which is exactly {1'b1, local_hi} in binary; otherwise {1'b0, local_lo}.
    assign term_pos = any_hi ? {1'b1, local_hi} : {1'b0, local_lo};

    logic [3:0]         run_len;       // number of matching bits found (0-15)
    logic signed [15:0] k;             // decoded regime value (signed)
    logic [3:0]         regime_len;    // total number of bits consumed by the regime field

    always_comb begin
        if (terminated)
            run_len = 4'd14 - term_pos;
        else
            run_len = 4'd15;

        if (run_bit)
            k = $signed({12'd0, run_len}) - 16'sd1;
        else
            k = -$signed({12'd0, run_len});

        if (terminated)
            regime_len = run_len + 4'd1;
        else
            regime_len = run_len; // == 15: regime fills the whole field, no room left
    end

    assign regime = {{3{k[15]}}, k[11:0]};

    logic [14:0] remainder;
    logic [14:0] shifted;

    assign remainder = posit_in[14:0];
    assign shifted    = remainder << regime_len;

    assign exponent = shifted[14:13];
    assign fraction = shifted[12:1];

endmodule

module LOD8(
    input  logic [7:0] in,
    output logic [2:0] out
);
    LOD8_new lod8_inst (
        .in(in),
        .out(out)
    );
endmodule



module LOD8_new(
    input  logic [7:0] in,
    output logic [2:0] out
);

    logic n0, n2, n3, n4, n6, n7, n9, n23;

    assign n0  = ~(in[4] | in[5]);   // NOR(in4, in5)
    assign n2  = ~(in[6] | in[5]);   // NOR(in6, in5)
    assign n3  = ~(in[3] & n0);      // NAND(in3, n0)
    assign n4  = ~(in[6] | in[7]);   // NOR(in6, in7)
    assign n6  = ~(n4    & n0);      // NAND(n4, n0)
    assign n7  = ~(n3    & n2);      // NAND(n3, n2)
    assign n9  = n4 ? n7 : in[7];    // MUX2(in7, n7, n4) -- sel = n4
    assign n23 = ~(n6    & n4);      // NAND(n6, n4)
    wire U;  // = NOT upper_empty, i.e. "upper 6 bits not all zero"
    assign U = n6 | in[3] | in[2];   // 2× OR2

    assign out[2] = n6;                  // free, no gate
    assign out[1] = n23 & U;             // 1× AND2
    assign out[0] = U ? n9 : in[1];      // 1× MUX2

endmodule

module LOD8_nandan_et_al (
    input  logic [7:0] in,
    output logic [7:0] out,
    output logic       zero
);

    logic p6, p5, p4, p3, p2, p1, p0;

    // Propagate "all higher bits are zero"
    assign p6 = ~in[7];
    assign p5 = p6 & ~in[6];
    assign p4 = p5 & ~in[5];
    assign p3 = p4 & ~in[4];
    assign p2 = p3 & ~in[3];
    assign p1 = p2 & ~in[2];
    assign p0 = p1 & ~in[1];

    // One-hot outputs
    assign out[7] = in[7];
    assign out[6] = p6 & in[6];
    assign out[5] = p5 & in[5];
    assign out[4] = p4 & in[4];
    assign out[3] = p3 & in[3];
    assign out[2] = p2 & in[2];
    assign out[1] = p1 & in[1];
    assign out[0] = p0 & in[0];

    // Zero flag
    assign zero = p0 & ~in[0];

endmodule

module LOD8_old(
    input  logic [7:0] in,
    output logic [2:0] out
);
    logic       n4;       // is the leading one in the upper nibble in[7:4]?
    logic [1:0] idx_hi, idx_lo;

    assign n4 = |in[7:4];

    LOD4 lod_hi (.in(in[7:4]), .out(idx_hi));
    LOD4 lod_lo (.in(in[3:0]), .out(idx_lo));

    assign out[2]   = n4;
    assign out[1:0] = n4 ? idx_hi : idx_lo;
endmodule


module LOD4(
    input  logic [3:0] in,
    output logic [1:0] out
);
    assign out = in[3] ? 2'b11 :
                 in[2] ? 2'b10 :
                 in[1] ? 2'b01 : 2'b00;
endmodule
