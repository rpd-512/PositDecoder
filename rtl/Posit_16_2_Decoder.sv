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
    logic [15:0]       diff16;      // diff[i] = posit_in[i] ^ run_bit, zero-padded to 16 bits
    logic [3:0]        any_set;     // any_set[n] = 1 if nibble n of diff16 has any bit set
    logic              terminated;  // 1 if an opposite (terminating) bit exists in the field
    logic [1:0]        nibble_idx;    // which nibble holds the overall leading one
    logic [3:0]        selected_nibble; // raw 4-bit data of the winning nibble (mux output)
    logic [1:0]        chosen_local;  // winning nibble's local leading-one position
    logic [3:0]        term_pos;      // absolute bit index (0-15) of the terminating bit
    logic [3:0]        run_len;       // number of matching bits found (0-15)
    logic signed [15:0] k;            // decoded regime value (signed)
    logic [3:0]        regime_len;    // total number of bits consumed by the regime field

    assign run_bit       = posit_in[14];
    assign diff16[13:0]  = posit_in[13:0] ^ {14{run_bit}}; // bit 14 excluded (always equal to itself)
    assign diff16[15:14] = 2'b00;                          // padding, always zero

    assign any_set[3] = |diff16[15:12];
    assign any_set[2] = |diff16[11:8];
    assign any_set[1] = |diff16[7:4];
    assign any_set[0] = |diff16[3:0];
    assign terminated = |any_set;

    LOD4 ldd_nibble_sel (.in(any_set), .out(nibble_idx));

    always_comb begin
        case (nibble_idx)
            2'd3: selected_nibble = diff16[15:12];
            2'd2: selected_nibble = diff16[11:8];
            2'd1: selected_nibble = diff16[7:4];
            default: selected_nibble = diff16[3:0];
        endcase
    end

    LOD4 ldd_local (.in(selected_nibble), .out(chosen_local));

    assign term_pos = {nibble_idx, chosen_local};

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

module LOD4(
    input  logic [3:0] in,
    output logic [1:0] out
);

    logic n4, n8;

    always_comb begin
        n4 = in[2] | in[3];
        n8 = n4 ? in[3] : in[1];

        out[1] = n4;
        out[0] = n8;
    end
endmodule

module LOD4_old(
    input  logic [3:0] in,
    output logic [1:0] out
);

    always_comb begin
        casez (in)
            4'b1???: out = 2'b11;
            4'b01??: out = 2'b10;
            4'b001?: out = 2'b01;
            4'b0001: out = 2'b00;
            default: out = 2'b00; // in == 4'b0000
        endcase
    end

endmodule